#include "builder.h"
#include <stdlib.h>
#include <string.h>

/* HASH UTILITIES */

/* Sentinel for nodes not yet visited by compute_info (bottom-up pass) */
#define ABSENT_HASH 0xDEADBEEFCAFEBABEULL

static uint64_t hash_mix(uint64_t a, uint64_t b)
{
    a ^= b + 0x9e3779b97f4a7c15ULL + (a << 12) + (a >> 4);
    return a;
}

static uint64_t hash_val(int32_t v)
{
    return (uint64_t)(uint32_t)v * 0x9e3779b97f4a7c15ULL;
}

/* HASH TABLE */

struct ht_slot {
    uint64_t key;
    int32_t  value;
    int      occupied;
};

struct ht {
    struct ht_slot *slots;
    int32_t         cap;   /* always a power of 2 */
    int32_t         count;
};

static void ht_init(struct ht *h, int32_t min_cap)
{
    int32_t c = 16;
    while (c < min_cap) c *= 2;
    h->cap   = c;
    h->count = 0;
    h->slots = calloc(c, sizeof(struct ht_slot));
}

static void ht_free(struct ht *h) { free(h->slots); }

static void ht_insert_raw(struct ht_slot *slots, int32_t cap,
                           uint64_t key, int32_t value)
{
    int32_t mask = cap - 1;
    int32_t idx  = (int32_t)(key & (uint64_t)mask);
    while (slots[idx].occupied) {
        if (slots[idx].key == key) { slots[idx].value = value; return; }
        idx = (idx + 1) & mask;
    }
    slots[idx] = (struct ht_slot){ .key = key, .value = value, .occupied = 1 };
}

static void ht_grow(struct ht *h)
{
    int32_t new_cap = h->cap * 2;
    struct ht_slot *new_slots = calloc(new_cap, sizeof(struct ht_slot));
    for (int32_t i = 0; i < h->cap; i++)
        if (h->slots[i].occupied)
            ht_insert_raw(new_slots, new_cap, h->slots[i].key, h->slots[i].value);
    free(h->slots);
    h->slots = new_slots;
    h->cap   = new_cap;
}

static void ht_insert(struct ht *h, uint64_t key, int32_t value)
{
    if (h->count * 10 > h->cap * 7)
        ht_grow(h);
    ht_insert_raw(h->slots, h->cap, key, value);
    h->count++;
}

/* Returns 1 if found, 0 otherwise.  *out set on hit. */
static int ht_lookup(const struct ht *h, uint64_t key, int32_t *out)
{
    int32_t mask = h->cap - 1;
    int32_t idx  = (int32_t)(key & (uint64_t)mask);
    while (h->slots[idx].occupied) {
        if (h->slots[idx].key == key) { *out = h->slots[idx].value; return 1; }
        idx = (idx + 1) & mask;
    }
    return 0;
}

/* PER-NODE INFO */

struct node_info {
    uint64_t content_hash;
    uint64_t topo_hash;        /* structure only, values stripped */
    int      is_uniform;
    int32_t  uniform_value;
    int32_t  subtree_height;   /* 0 for a leaf */
};

#define TOPO_LEAF 0xAAAAAAAAAAAAAAAAULL
#define TOPO_MIX  0x5555555555555555ULL

static int node_exists(const int32_t *vals, int32_t n, int32_t i)
{
    return i >= 0 && i < n && vals[i] != CHAIN_NULL_VALUE;
}

/*
 * Bottom-up pass: for every live node compute content hash, uniformity,
 * and subtree height.
 *
 * Content hash = mix(value, left_hash, right_hash).
 * Uniform iff both children (if present) are uniform with the same value
 * as this node.
 */
static struct node_info *compute_info(const int32_t *vals, int32_t n,
                                      int32_t k)
{
    struct node_info *info = calloc(n, sizeof(struct node_info));

    for (int32_t i = n - 1; i >= 0; i--) {
        if (!node_exists(vals, n, i))
            continue;

        /* Check which children exist */
        int any_child = 0;
        for (int32_t c = 0; c < k; c++) {
            int32_t child = k * i + 1 + c;
            if (node_exists(vals, n, child)) { any_child = 1; break; }
        }

        /* Content hash: mix value with all children's hashes */
        uint64_t ch = hash_val(vals[i]);
        uint64_t th = TOPO_MIX;
        int32_t max_child_h = -1;
        int all_uniform = 1;

        for (int32_t c = 0; c < k; c++) {
            int32_t child = k * i + 1 + c;
            int has = node_exists(vals, n, child);
            ch = hash_mix(ch, has ? info[child].content_hash : ABSENT_HASH);
            th = hash_mix(th, has ? info[child].topo_hash    : ABSENT_HASH);
            if (has) {
                if (info[child].subtree_height > max_child_h)
                    max_child_h = info[child].subtree_height;
                if (!info[child].is_uniform ||
                    info[child].uniform_value != vals[i])
                    all_uniform = 0;
            }
        }

        info[i].content_hash = ch;

        if (!any_child) {
            info[i].topo_hash       = TOPO_LEAF;
            info[i].subtree_height  = 0;
            info[i].is_uniform      = 1;
            info[i].uniform_value   = vals[i];
        } else {
            info[i].topo_hash       = th;
            info[i].subtree_height  = 1 + max_child_h;
            info[i].is_uniform      = all_uniform;
            info[i].uniform_value   = vals[i];
        }
    }
    return info;
}

/* PRE-ORDER EMISSION */

/*
 * Walk the tree in pre-order.  For each node:
 *   - hash already seen  -> REFERENCE, skip children
 *   - uniform, height>0  -> UNIFORM,   skip children
 *   - otherwise           -> NODE,      recurse into children
 *
 * Pre-order guarantees every reference points to an earlier entry.
 */
static void emit_dag(const int32_t *vals, int32_t n, int32_t k,
                     const struct node_info *info,
                     struct chain *out, struct ht *seen)
{
    int32_t *stack = malloc(n * sizeof(int32_t));
    int top = 0;

    if (node_exists(vals, n, 0))
        stack[top++] = 0;

    while (top > 0) {
        int32_t i = stack[--top];

        int32_t existing;
        if (ht_lookup(seen, info[i].content_hash, &existing)) {
            chain_append_ref(out, i, existing);
            continue;
        }

        if (info[i].is_uniform && info[i].subtree_height > 0) {
            int32_t idx = out->length;
            chain_append_uniform(out, i, info[i].uniform_value,
                                 info[i].subtree_height);
            ht_insert(seen, info[i].content_hash, idx);
            continue;
        }

        int32_t idx = out->length;
        chain_append_node(out, i, vals[i]);
        ht_insert(seen, info[i].content_hash, idx);

        /* Push children in reverse order so child 0 is popped first */
        for (int32_t c = k - 1; c >= 0; c--) {
            int32_t child = k * i + 1 + c;
            if (node_exists(vals, n, child))
                stack[top++] = child;
        }
    }

    free(stack);
}

/* PUBLIC API — PASS 1 ONLY */

void chain_build_dag(const int32_t *vals, int32_t n, int32_t k,
                     struct chain *out)
{
    chain_init(out, k);
    if (n == 0 || !node_exists(vals, n, 0))
        return;

    struct node_info *info = compute_info(vals, n, k);
    struct ht seen;
    ht_init(&seen, n < 16 ? 16 : n);

    emit_dag(vals, n, k, info, out, &seen);

    ht_free(&seen);
    free(info);
}

/* PASS 2: SIMILARITY COMPRESSION */

/* Diff list: positions where target subtree differs from representative */
struct diff_list {
    int32_t *addrs;
    int32_t *vals;
    int32_t  count;
    int32_t  cap;
};

static void dl_init(struct diff_list *d)
{
    d->cap   = 16;
    d->count = 0;
    d->addrs = malloc(d->cap * sizeof(int32_t));
    d->vals  = malloc(d->cap * sizeof(int32_t));
}

static void dl_push(struct diff_list *d, int32_t addr, int32_t val)
{
    if (d->count == d->cap) {
        d->cap *= 2;
        d->addrs = realloc(d->addrs, d->cap * sizeof(int32_t));
        d->vals  = realloc(d->vals,  d->cap * sizeof(int32_t));
    }
    d->addrs[d->count] = addr;
    d->vals[d->count]  = val;
    d->count++;
}

static void dl_free(struct diff_list *d)
{
    free(d->addrs);
    free(d->vals);
}

/*
 * Walk two subtrees with identical topology in parallel.
 * Collect positions (in target's address space) where values differ.
 */
static void collect_diffs(const int32_t *tree, int32_t n, int32_t k,
                          int32_t rep, int32_t tgt,
                          struct diff_list *out)
{
    int32_t sa[64], sb[64];
    int top = 0;
    sa[top] = rep; sb[top] = tgt; top++;

    while (top > 0) {
        --top;
        int32_t a = sa[top], b = sb[top];
        if (tree[a] != tree[b])
            dl_push(out, b, tree[b]);

        for (int32_t c = k - 1; c >= 0; c--) {
            int32_t ca = k * a + 1 + c;
            int32_t cb = k * b + 1 + c;
            if (node_exists(tree, n, ca) && node_exists(tree, n, cb)) {
                sa[top] = ca; sb[top] = cb; top++;
            }
        }
    }
}

/*
 * Count how many chain entries the DAG uses for the subtree rooted at
 * `root`: simulate a pre-order DAG emission and count entries.
 */
static int32_t subtree_dag_cost(const int32_t *tree, int32_t n, int32_t k,
                                const struct node_info *info, int32_t root)
{
    struct ht local;
    ht_init(&local, 64);
    int32_t stk[64];
    int top = 0;
    int32_t cost = 0;

    stk[top++] = root;
    while (top > 0) {
        int32_t i = stk[--top];
        cost++;
        int32_t d;
        if (ht_lookup(&local, info[i].content_hash, &d))
            continue;
        ht_insert(&local, info[i].content_hash, 0);
        if (info[i].is_uniform && info[i].subtree_height > 0)
            continue;
        for (int32_t c = k - 1; c >= 0; c--) {
            int32_t child = k * i + 1 + c;
            if (node_exists(tree, n, child)) stk[top++] = child;
        }
    }
    ht_free(&local);
    return cost;
}

/* A similarity replacement record */
struct sim_target {
    int32_t        tgt_root;
    int32_t        rep_root;
    int32_t        dag_cost;   /* DAG entries for this subtree (for sorting) */
    struct diff_list diffs;
};

/*
 * Identify canonical subtree roots via a pre-order walk (same traversal
 * order as emit_dag), then group by topology hash, check economy, and
 * collect similarity targets.
 */
static struct sim_target *find_similarities(const int32_t *tree, int32_t n,
                                            int32_t k,
                                            const struct node_info *info,
                                            int32_t *out_count)
{
    *out_count = 0;

    /* Pass over tree to find canonical roots (first-seen content hashes) */
    struct ht content_seen;
    ht_init(&content_seen, n < 16 ? 16 : n);

    int32_t *canon  = malloc(n * sizeof(int32_t));
    int32_t  ncanon = 0;

    {
        int32_t *stk = malloc(n * sizeof(int32_t));
        int top = 0;
        if (node_exists(tree, n, 0)) stk[top++] = 0;
        while (top > 0) {
            int32_t i = stk[--top];
            int32_t d;
            if (ht_lookup(&content_seen, info[i].content_hash, &d))
                continue;
            ht_insert(&content_seen, info[i].content_hash, i);
            canon[ncanon++] = i;
            if (info[i].is_uniform && info[i].subtree_height > 0)
                continue;
            for (int32_t c = k - 1; c >= 0; c--) {
                int32_t child = k * i + 1 + c;
                if (node_exists(tree, n, child)) stk[top++] = child;
            }
        }
        free(stk);
    }
    ht_free(&content_seen);

    /* Group canonical roots by topology hash */
    struct ht topo_rep;   /* topo_hash -> representative canonical root */
    ht_init(&topo_rep, ncanon < 16 ? 16 : ncanon);

    struct sim_target *targets = malloc(ncanon * sizeof(struct sim_target));

    for (int32_t ci = 0; ci < ncanon; ci++) {
        int32_t root = canon[ci];
        int32_t rep;
        if (!ht_lookup(&topo_rep, info[root].topo_hash, &rep)) {
            ht_insert(&topo_rep, info[root].topo_hash, root);
            continue;
        }
        /* Same topology as rep.  Compute diffs and check economy. */
        struct diff_list diffs;
        dl_init(&diffs);
        collect_diffs(tree, n, k, rep, root, &diffs);

        int32_t dag_cost = subtree_dag_cost(tree, n, k, info, root);
        int32_t sim_cost = 1 + diffs.count;   /* 1 reference + corrections */

        if (sim_cost < dag_cost) {
            targets[*out_count] = (struct sim_target){
                .tgt_root = root, .rep_root = rep,
                .dag_cost = dag_cost, .diffs = diffs
            };
            (*out_count)++;
        } else {
            dl_free(&diffs);
        }
    }

    ht_free(&topo_rep);
    free(canon);
    return targets;
}

/*
 * Pre-order emission with similarity references.
 *
 * Same walk as emit_dag, with one extra check: if the current node is a
 * similarity target, emit REFERENCE + correction NODEs instead.
 *
 * Sub-subtrees of a replaced target that are shared elsewhere get
 * re-canonicalized naturally: they won't be in emit_seen when the other
 * occurrence is visited, so the other occurrence becomes canonical.
 */
static void emit_with_sim(const int32_t *tree, int32_t n, int32_t k,
                          const struct node_info *info,
                          const struct sim_target *targets, int32_t ntargets,
                          struct chain *out)
{
    /* Build lookup: target root address -> index in targets[] */
    struct ht sim_lu;
    ht_init(&sim_lu, ntargets < 16 ? 16 : ntargets + 1);
    for (int32_t i = 0; i < ntargets; i++)
        ht_insert(&sim_lu, (uint64_t)targets[i].tgt_root, i);

    struct ht emit_seen;   /* content_hash -> entry index */
    ht_init(&emit_seen, n < 16 ? 16 : n);

    int32_t *stack = malloc(n * sizeof(int32_t));
    int top = 0;
    if (node_exists(tree, n, 0))
        stack[top++] = 0;

    while (top > 0) {
        int32_t i = stack[--top];

        /* Identity sharing (same as Pass 1) */
        int32_t existing;
        if (ht_lookup(&emit_seen, info[i].content_hash, &existing)) {
            chain_append_ref(out, i, existing);
            continue;
        }

        /* Similarity target? */
        int32_t si;
        if (ht_lookup(&sim_lu, (uint64_t)i, &si)) {
            const struct sim_target *st = &targets[si];
            /* Representative must already be emitted (pre-order). */
            int32_t rep_entry;
            if (ht_lookup(&emit_seen, info[st->rep_root].content_hash,
                          &rep_entry)) {
                int32_t ref_idx = out->length;
                chain_append_ref(out, i, rep_entry);
                ht_insert(&emit_seen, info[i].content_hash, ref_idx);
                for (int32_t d = 0; d < st->diffs.count; d++)
                    chain_append_node(out, st->diffs.addrs[d],
                                      st->diffs.vals[d]);
                continue;
            }
            /* Rep not yet emitted — fall through to normal emission.
               (shouldn't happen if rep precedes target in pre-order) */
        }

        /* Uniform */
        if (info[i].is_uniform && info[i].subtree_height > 0) {
            int32_t idx = out->length;
            chain_append_uniform(out, i, info[i].uniform_value,
                                 info[i].subtree_height);
            ht_insert(&emit_seen, info[i].content_hash, idx);
            continue;
        }

        /* Plain node */
        int32_t idx = out->length;
        chain_append_node(out, i, tree[i]);
        ht_insert(&emit_seen, info[i].content_hash, idx);

        for (int32_t c = k - 1; c >= 0; c--) {
            int32_t child = k * i + 1 + c;
            if (node_exists(tree, n, child))
                stack[top++] = child;
        }
    }

    free(stack);
    ht_free(&emit_seen);
    ht_free(&sim_lu);
}

/* PUBLIC API — FULL BUILD */

/* Compare sim_targets: most entries saved first (descending) */
static int sim_target_cmp(const void *a, const void *b)
{
    const struct sim_target *sa = a, *sb = b;
    /* saved = dag_cost - sim_cost = dag_cost - (1 + diffs.count)
       Higher saved first -> descending */
    int32_t sa_saved = sa->dag_cost - (1 + sa->diffs.count);
    int32_t sb_saved = sb->dag_cost - (1 + sb->diffs.count);
    if (sb_saved != sa_saved) return (sb_saved > sa_saved) ? 1 : -1;
    return 0;
}

void chain_build(const int32_t *vals, int32_t n, int32_t k,
                 struct chain *out)
{
    chain_init(out, k);
    if (n == 0 || !node_exists(vals, n, 0))
        return;

    struct node_info *info = compute_info(vals, n, k);

    /* Pass 2 analysis */
    int32_t ntargets;
    struct sim_target *targets = find_similarities(vals, n, k, info, &ntargets);

    /* Build DAG as baseline */
    {
        struct ht seen;
        ht_init(&seen, n < 16 ? 16 : n);
        emit_dag(vals, n, k, info, out, &seen);
        ht_free(&seen);
    }

    if (ntargets > 0) {
        /* Sort candidates: most corrections saved first */
        qsort(targets, ntargets, sizeof(struct sim_target), sim_target_cmp);

        /*
         * Apply one candidate at a time.  accepted[] tracks which
         * targets are currently active.  For each candidate, rebuild
         * with all accepted targets plus this one.  If the chain got
         * shorter, accept it; otherwise discard.
         */
        int *accepted = calloc(ntargets, sizeof(int));
        int32_t n_accepted = 0;

        for (int32_t ci = 0; ci < ntargets; ci++) {
            /* Build target list: accepted so far + candidate ci */
            struct sim_target *try_list = malloc((n_accepted + 1) *
                                                  sizeof(struct sim_target));
            int32_t ti = 0;
            for (int32_t j = 0; j < ci; j++)
                if (accepted[j])
                    try_list[ti++] = targets[j];
            try_list[ti++] = targets[ci];

            struct chain trial;
            chain_init(&trial, k);
            emit_with_sim(vals, n, k, info, try_list, ti, &trial);

            if (trial.length < out->length) {
                chain_free(out);
                *out = trial;
                accepted[ci] = 1;
                n_accepted++;
            } else {
                chain_free(&trial);
            }
            free(try_list);
        }

        free(accepted);
    }

    for (int32_t i = 0; i < ntargets; i++)
        dl_free(&targets[i].diffs);
    free(targets);
    free(info);
}

void chain_build_with_stats(const int32_t *vals, int32_t n, int32_t k,
                            struct chain *out, struct build_stats *stats)
{
    if (n == 0 || !node_exists(vals, n, 0)) {
        chain_init(out, k);
        *stats = (struct build_stats){ 0, 0, 0 };
        return;
    }

    /* Count live nodes */
    int32_t live = 0;
    for (int32_t i = 0; i < n; i++)
        if (vals[i] != CHAIN_NULL_VALUE)
            live++;
    stats->tree_nodes = live;

    /* Pass 1 — build DAG to measure D */
    struct chain dag;
    chain_build_dag(vals, n, k, &dag);
    stats->dag_entries = dag.length;
    chain_free(&dag);

    /* Full build (Pass 1 + Pass 2) */
    chain_build(vals, n, k, out);
    stats->chain_entries = out->length;
}

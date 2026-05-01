#include "chain.h"
#include <stdlib.h>
#include <string.h>

/* HEAP-LAYOUT HELPERS */

int address_is_descendant(int32_t query, int32_t root, int32_t k)
{
    if (query < root)
        return 0;
    int32_t a = query;
    while (a > root)
        a = (a - 1) / k;
    return a == root;
}

int address_depth_under(int32_t query, int32_t root, int32_t k)
{
    if (query == root)
        return 0;
    if (query < root)
        return -1;
    int depth = 0;
    int32_t a = query;
    while (a > root) {
        a = (a - 1) / k;
        depth++;
    }
    return a == root ? depth : -1;
}

/* LIFECYCLE */

void chain_init(struct chain *c, int32_t k)
{
    c->capacity = CHAIN_INIT_CAP;
    c->length = 0;
    c->k = k;
    c->entries = malloc(c->capacity * sizeof(struct entry));
}

void chain_free(struct chain *c)
{
    free(c->entries);
    c->entries = NULL;
    c->length = 0;
    c->capacity = 0;
}

/* INTERNAL */

static void chain_grow(struct chain *c)
{
    c->capacity *= 2;
    c->entries = realloc(c->entries, c->capacity * sizeof(struct entry));
}

/* APPEND */

void chain_append_node(struct chain *c, int32_t address, int32_t value)
{
    if (c->length == c->capacity)
        chain_grow(c);
    struct entry *e = &c->entries[c->length++];
    entry_set(e, ENTRY_NODE, address);
    e->value   = value;
    e->pointer = 0;
}

void chain_append_ref(struct chain *c, int32_t address, int32_t pointer)
{
    if (c->length == c->capacity)
        chain_grow(c);
    struct entry *e = &c->entries[c->length++];
    entry_set(e, ENTRY_REFERENCE, address);
    e->value   = 0;
    e->pointer = pointer;
}

void chain_append_uniform(struct chain *c, int32_t address, int32_t value,
                           int32_t height)
{
    if (c->length == c->capacity)
        chain_grow(c);
    struct entry *e = &c->entries[c->length++];
    entry_set(e, ENTRY_UNIFORM, address);
    e->value  = value;
    e->height = height;
}

void chain_mutate(struct chain *c, int32_t address, int32_t value)
{
    chain_append_node(c, address, value);
}

/* RESOLUTION */

static int entry_covers(const struct entry *e, int32_t query, int32_t k)
{
    int32_t addr = entry_addr(e);
    switch (entry_type(e)) {
    case ENTRY_NODE:
        return addr == query;
    case ENTRY_UNIFORM: {
        int d = address_depth_under(query, addr, k);
        return d >= 0 && d <= e->height;
    }
    case ENTRY_REFERENCE:
        return address_is_descendant(query, addr, k);
    }
    return 0;
}

static int32_t remap_address(int32_t query, int32_t src_root,
                              int32_t dst_root, int32_t k)
{
    if (query == src_root)
        return dst_root;

    int32_t path[64];
    int depth = 0;
    int32_t a = query;
    while (a != src_root) {
        path[depth++] = (a - 1) % k;
        a = (a - 1) / k;
    }

    int32_t result = dst_root;
    for (int i = depth - 1; i >= 0; i--)
        result = k * result + 1 + path[i];

    return result;
}

int32_t chain_resolve(const struct chain *c, int32_t address)
{
    int32_t query = address;
    int32_t k = c->k;

    int max_ref_depth = c->length;

    for (int ref_step = 0; ref_step < max_ref_depth; ref_step++) {
        for (int i = c->length - 1; i >= 0; i--) {
            const struct entry *e = &c->entries[i];
            if (!entry_covers(e, query, k))
                continue;

            switch (entry_type(e)) {
            case ENTRY_NODE:
                return e->value;
            case ENTRY_UNIFORM:
                return e->value;
            case ENTRY_REFERENCE:
                query = remap_address(query, entry_addr(e),
                                      entry_addr(&c->entries[e->pointer]), k);
                goto next_ref_step;
            }
        }
        return CHAIN_NULL_VALUE;
next_ref_step:;
    }

    return CHAIN_NULL_VALUE;
}

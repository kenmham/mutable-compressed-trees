#include "chain.h"
#include "builder.h"
#include <stdio.h>
#include <assert.h>

static void test_complete_unique(void)
{
    /*       0(10)
     *      /     \
     *   1(20)   2(30)
     *   / \     / \
     * 3(40)4(50)5(60)6(70)
     *
     * All unique values -> no sharing -> K = N = 7
     */
    int32_t vals[] = { 10, 20, 30, 40, 50, 60, 70 };
    struct chain c;
    struct build_stats s;

    chain_build_with_stats(vals, 7, 2, &c, &s);

    printf("unique:  N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    assert(s.tree_nodes == 7);
    assert(s.dag_entries == 7);

    /* Verify resolution */
    for (int i = 0; i < 7; i++) {
        int32_t got = chain_resolve(&c, i);
        assert(got == vals[i]);
    }

    chain_free(&c);
    printf("  PASS\n");
}

static void test_uniform(void)
{
    /*       0(5)
     *      /    \
     *   1(5)   2(5)
     *   / \    / \
     * 3(5)4(5)5(5)6(5)
     *
     * Fully uniform -> 1 UNIFORM entry + references = very few entries
     */
    int32_t vals[] = { 5, 5, 5, 5, 5, 5, 5 };
    struct chain c;
    struct build_stats s;

    chain_build_with_stats(vals, 7, 2, &c, &s);

    printf("uniform: N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    assert(s.tree_nodes == 7);
    /* The root is uniform height 2: 1 entry covers all 7 nodes */
    assert(s.dag_entries == 1);

    for (int i = 0; i < 7; i++) {
        int32_t got = chain_resolve(&c, i);
        assert(got == 5);
    }

    chain_free(&c);
    printf("  PASS\n");
}

static void test_shared_subtrees(void)
{
    /*       0(1)
     *      /    \
     *   1(2)   2(2)       <- identical subtrees
     *   / \    / \
     * 3(3)4(4)5(3)6(4)
     *
     * Subtrees at 1 and 2 are identical.  DAG should share them.
     * Distinct subtrees: leaf(3), leaf(4), node(2,leaf3,leaf4), root(1,...)
     * K = 4 (root + one copy of the subtree + two leaf types) + 1 ref for node 2
     * Actually: leaf(3) emitted, leaf(4) emitted, node 1 emitted (3 entries so far),
     *           node 2 is identical to node 1 -> REFERENCE (1 entry).
     *           root node 0 emitted (1 entry).
     * Pre-order: 0(NODE), 1(NODE), 3(NODE), 4(NODE), 2(REF->1) = 5 entries.
     * Wait — leaves 5,6 are covered by the reference to 1.
     */
    int32_t vals[] = { 1, 2, 2, 3, 4, 3, 4 };
    struct chain c;
    struct build_stats s;

    chain_build_with_stats(vals, 7, 2, &c, &s);

    printf("shared:  N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    assert(s.tree_nodes == 7);
    /* Pre-order: NODE(0), NODE(1), NODE(3), NODE(4), REF(2->1) = 5 */
    assert(s.dag_entries == 5);

    for (int i = 0; i < 7; i++) {
        int32_t got = chain_resolve(&c, i);
        assert(got == vals[i]);
    }

    chain_free(&c);
    printf("  PASS\n");
}

static void test_mutation(void)
{
    /* Start from shared tree, mutate one value */
    int32_t vals[] = { 1, 2, 2, 3, 4, 3, 4 };
    struct chain c;
    chain_build_dag(vals, 7, 2, &c);

    /* Mutate: change address 5 from 3 to 99 */
    chain_mutate(&c, 5, 99);

    assert(chain_resolve(&c, 5) == 99);
    /* Other nodes unchanged */
    assert(chain_resolve(&c, 0) == 1);
    assert(chain_resolve(&c, 1) == 2);
    assert(chain_resolve(&c, 2) == 2);
    assert(chain_resolve(&c, 3) == 3);
    assert(chain_resolve(&c, 4) == 4);
    assert(chain_resolve(&c, 6) == 4);

    chain_free(&c);
    printf("mutate:  PASS\n");
}

static void test_large_uniform(void)
{
    /* 1023-node complete binary tree, all value 7 */
    int32_t vals[1023];
    for (int i = 0; i < 1023; i++) vals[i] = 7;

    struct chain c;
    struct build_stats s;
    chain_build_with_stats(vals, 1023, 2, &c, &s);

    printf("big_uni: N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    assert(s.tree_nodes == 1023);
    assert(s.dag_entries == 1);

    for (int i = 0; i < 1023; i++)
        assert(chain_resolve(&c, i) == 7);

    chain_free(&c);
    printf("  PASS\n");
}

static void test_similarity(void)
{
    /*
     *       0(1)
     *      /    \
     *   1(2)   2(2)       <- same topology, same values except leaf
     *   / \    / \
     * 3(3)4(4)5(3)6(99)   <- node 6 differs from node 4
     *
     * DAG: all subtrees distinct (node 6 != node 4 -> subtree at 2 != subtree at 1).
     *   Pre-order: NODE(0), NODE(1), NODE(3), NODE(4), NODE(2), REF(5->3), NODE(6)
     *   D = 6
     *
     * Similarity: subtrees at 1 and 2 have same topology.
     *   1 difference (node 6 vs node 4).  sim_cost = 1 + 1 = 2.
     *   dag_cost of subtree at 2 = 3 (NODE(2), REF(5->3), NODE(6)).
     *   2 < 3, so replace subtree 2 with REF(2->1) + NODE(6,99).
     *   K = 5 (NODE(0), NODE(1), NODE(3), NODE(4), REF(2->1), NODE(6,99))
     *   Wait — that's 6 entries. Let me recount:
     *   NODE(0), NODE(1), NODE(3), NODE(4) = 4 entries for the canonical parts
     *   REF(2 -> entry_of_1) = 1 entry
     *   NODE(6, 99) = 1 correction
     *   Total K = 6.  But D = 7 (0,1,2,3,4,5,6 where 5 refs 3 so D = 6... wait)
     *
     * Let me just check: K_sim < K_dag.
     */
    int32_t vals[] = { 1, 2, 2, 3, 4, 3, 99 };
    struct chain c;
    struct build_stats s;

    chain_build_with_stats(vals, 7, 2, &c, &s);

    printf("simil:   N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    assert(s.tree_nodes == 7);
    assert(s.chain_entries < s.dag_entries);  /* similarity must improve on DAG */

    /* Verify every address resolves correctly */
    for (int i = 0; i < 7; i++) {
        int32_t got = chain_resolve(&c, i);
        assert(got == vals[i]);
    }

    chain_free(&c);
    printf("  PASS\n");
}

static void test_similarity_large(void)
{
    /*
     * 15-node complete binary tree (height 3).
     * Left and right subtrees of root have same topology.
     * Left subtree: all values 10.
     * Right subtree: all values 10 except one leaf is 99.
     *
     * DAG should share the fully-uniform left subtree but not the right.
     * Similarity should reference right -> left with 1 correction.
     */
    int32_t vals[15];
    vals[0] = 1;
    /* Left subtree (nodes 1..6): all 10 */
    for (int i = 1; i <= 6; i++) vals[i] = 10;
    /* Right subtree (nodes 7..14 mapped to 2..6 children): all 10 except one */
    for (int i = 7; i <= 14; i++) vals[i] = 10;
    /* Wait, heap for 15 nodes: root=0, children of i at 2i+1,2i+2 */
    /* Subtree of 1: 1,3,4,7,8,9,10 */
    /* Subtree of 2: 2,5,6,11,12,13,14 */
    vals[0] = 1;
    for (int i = 1; i <= 14; i++) vals[i] = 10;
    vals[14] = 99;  /* one leaf in right subtree differs */

    struct chain c;
    struct build_stats s;
    chain_build_with_stats(vals, 15, 2, &c, &s);

    printf("sim_lg:  N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    assert(s.tree_nodes == 15);
    assert(s.chain_entries < s.dag_entries);

    for (int i = 0; i < 15; i++) {
        int32_t got = chain_resolve(&c, i);
        if (got != vals[i]) {
            printf("  FAIL at addr %d: expected %d got %d\n", i, vals[i], got);
            assert(0);
        }
    }

    chain_free(&c);
    printf("  PASS\n");
}

int main(void)
{
    test_complete_unique();
    test_uniform();
    test_shared_subtrees();
    test_mutation();
    test_large_uniform();
    test_similarity();
    test_similarity_large();
    printf("\nAll tests passed.\n");
    return 0;
}

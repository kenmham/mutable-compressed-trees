#include "chain.h"
#include "builder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

/*
 * Full tic-tac-toe game tree.  k=9 (one child per cell).
 * Children of node i at 9*i+1 through 9*i+9.
 * Child j means "place a mark in cell j" (0-indexed).
 * Node value = the cell that was played to reach this node.
 * Root value = 0 (no move).
 *
 * We generate all legal continuations (no moves after a win).
 */

#define K 9
#define X_VAL  1
#define O_VAL -1

static int check_win(const int *board)
{
    static const int lines[8][3] = {
        {0,1,2},{3,4,5},{6,7,8},
        {0,3,6},{1,4,7},{2,5,8},
        {0,4,8},{2,4,6}
    };
    for (int i = 0; i < 8; i++) {
        int s = board[lines[i][0]] + board[lines[i][1]] + board[lines[i][2]];
        if (s == 3 || s == -3) return 1;
    }
    return 0;
}

static int32_t *tree;
static int32_t  tree_cap;
static int32_t  tree_max_idx;

static void grow_to(int32_t need)
{
    if (need > tree_max_idx) tree_max_idx = need;
    while (tree_cap <= need) {
        int32_t old = tree_cap;
        tree_cap *= 2;
        tree = realloc(tree, tree_cap * sizeof(int32_t));
        for (int32_t i = old; i < tree_cap; i++)
            tree[i] = CHAIN_NULL_VALUE;
    }
}

static void build(int32_t idx, int *board, int depth)
{
    /* Try each cell */
    int player = (depth % 2 == 0) ? X_VAL : O_VAL;
    for (int cell = 0; cell < 9; cell++) {
        if (board[cell] != 0) continue;

        int32_t child = (int32_t)K * idx + 1 + cell;
        grow_to(child);
        tree[child] = cell;

        board[cell] = player;
        if (!check_win(board) && depth + 1 < 7)
            build(child, board, depth + 1);
        board[cell] = 0;
    }
}

int main(void)
{
    tree_cap = 1024;
    tree = malloc(tree_cap * sizeof(int32_t));
    for (int32_t i = 0; i < tree_cap; i++)
        tree[i] = CHAIN_NULL_VALUE;

    tree_max_idx = 0;
    tree[0] = 0; /* root */
    int board[9] = {0};
    build(0, board, 0);

    /* Trim to actual size */
    int32_t actual_size = tree_max_idx + 1;

    /* Count live nodes */
    int32_t live = 0;
    for (int32_t i = 0; i < actual_size; i++)
        if (tree[i] != CHAIN_NULL_VALUE)
            live++;

    printf("array_size=%d  live_nodes=%d\n", actual_size, live);

    /* Build chain */
    struct chain c;
    struct build_stats s;
    chain_build_with_stats(tree, actual_size, K, &c, &s);

    printf("N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);
    printf("ratio N/D=%.1f  N/K=%.1f\n",
           (double)s.tree_nodes / s.dag_entries,
           (double)s.tree_nodes / s.chain_entries);

    /* Verify */
    int32_t checked = 0;
    for (int32_t i = 0; i < actual_size; i++) {
        if (tree[i] == CHAIN_NULL_VALUE) continue;
        int32_t got = chain_resolve(&c, i);
        if (got != tree[i]) {
            fprintf(stderr, "VERIFY FAIL addr=%d expected=%d got=%d\n",
                    i, tree[i], got);
            assert(0);
        }
        checked++;
    }
    printf("verified %d nodes OK\n", checked);

    printf("chain bytes: %zu  (vs naive %zu)\n",
           (size_t)s.chain_entries * sizeof(struct entry),
           (size_t)s.tree_nodes * sizeof(int32_t));

    chain_free(&c);
    free(tree);
    return 0;
}

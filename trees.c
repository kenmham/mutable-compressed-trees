#include "trees.h"
#include "chain.h"
#include <stdlib.h>
#include <string.h>

/*
 * N-queens backtracking search tree.
 *
 * The tree is k-ary with k = n.  Children of node at index i occupy
 * indices k*i+1 through k*i+k.  Child j (0-indexed) represents
 * placing a queen in column j at the next row.
 *
 * We only create children for valid placements (no conflicts with
 * queens placed in ancestor rows).  Invalid columns are left as
 * CHAIN_NULL_VALUE.
 */

/* Check whether placing a queen at (row, col) conflicts with any
   queen in rows 0..row-1 recorded in placements[]. */
static int is_valid(const int *placements, int row, int col)
{
    for (int r = 0; r < row; r++) {
        int c = placements[r];
        if (c == col || abs(c - col) == abs(r - row))
            return 0;
    }
    return 1;
}

/* Recursively build the search tree.
 *   idx         — current node's index in the heap array
 *   row         — current row (depth in tree)
 *   n           — board size / branching factor
 *   placements  — column placed at each ancestor row (length = row)
 *   tree        — heap array being filled
 *   cap         — current capacity of tree[]
 *
 * Returns the (possibly grown) tree pointer.
 */
static int32_t *build_nq(int32_t idx, int row, int n,
                          int *placements, int32_t *tree,
                          int32_t *cap)
{
    if (row >= n)
        return tree;

    for (int col = 0; col < n; col++) {
        if (!is_valid(placements, row, col))
            continue;

        int32_t child_idx = (int32_t)n * idx + 1 + col;

        /* Grow array if needed */
        while (child_idx >= *cap) {
            int32_t old_cap = *cap;
            *cap *= 2;
            tree = realloc(tree, *cap * sizeof(int32_t));
            memset(tree + old_cap, 0, (size_t)(*cap - old_cap) * sizeof(int32_t));
            for (int32_t j = old_cap; j < *cap; j++)
                tree[j] = CHAIN_NULL_VALUE;
        }

        tree[child_idx] = col;
        placements[row] = col;
        tree = build_nq(child_idx, row + 1, n, placements, tree, cap);
    }

    return tree;
}

int32_t *nqueens_search_tree(int n, int32_t *out_size)
{
    int32_t cap = (int32_t)n + 2;  /* root + first level, will grow */
    int32_t *tree = malloc(cap * sizeof(int32_t));
    for (int32_t i = 0; i < cap; i++)
        tree[i] = CHAIN_NULL_VALUE;

    /* Root is a virtual node (no queen placed), value 0 */
    tree[0] = 0;

    int *placements = calloc(n, sizeof(int));
    tree = build_nq(0, 0, n, placements, tree, &cap);
    free(placements);

    *out_size = cap;
    return tree;
}

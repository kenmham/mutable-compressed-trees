#ifndef TREES_H
#define TREES_H

#include <stdint.h>

/*
 * Generate the full N-queens backtracking search tree for an n×n board.
 *
 * Each node's value is the column placed at that row (0-indexed).
 * The root has branching factor n (one child per column in row 0).
 * Interior nodes have up to n children (columns tried at the next row).
 * Children that violate a constraint are still present (the solver
 * explored them) but are leaves — they have no children.
 *
 * Returns a heap-indexed array (k-ary with k = n) where children of
 * node i occupy addresses n*i+1 through n*i+n.  Absent nodes are
 * set to CHAIN_NULL_VALUE.
 *
 * The caller must free the returned array.
 *
 *   n         — board size (and branching factor)
 *   out_size  — set to the length of the returned array
 */
int32_t *nqueens_search_tree(int n, int32_t *out_size);

#endif

#ifndef BUILDER_H
#define BUILDER_H

#include "chain.h"
#include <stdint.h>

/*
 * Input: a tree as a flat array in k-ary heap layout.
 *   values[i] is the value at node i.
 *   CHAIN_NULL_VALUE means node i does not exist (sparse tree).
 *   n is the array length (capacity, not node count).
 *   k is the branching factor (children of i at k*i+1 through k*i+k).
 *
 * Pass 1 (§5): bottom-up DAG construction.  O(N).
 *   - Detect uniform subtrees, emit UNIFORM entries.
 *   - Content-hash each subtree (value + children hashes).
 *   - Deduplicate: first occurrence emits NODE, repeats emit REFERENCE.
 *   Result: chain equivalent to the minimal DAG.
 *
 * Pass 2 (§5): similarity compression.  O(D).
 *   - Group D distinct subtrees by topology hash (content hash with
 *     values stripped).
 *   - Within each group, pick a representative.
 *   - For each non-representative, count differing positions.
 *   - If reference + corrections < existing DAG cost, replace.
 *   Result: chain length K <= D.
 */

/* Full two-pass build.  Writes into *out, which must be uninitialized
   (chain_init is called internally). */
void chain_build(const int32_t *values, int32_t n, int32_t k,
                 struct chain *out);

/* Pass 1 only (identity sharing = DAG).  Useful for measuring
   the compression floor independently. */
void chain_build_dag(const int32_t *values, int32_t n, int32_t k,
                     struct chain *out);

/*
 * Build stats, filled by the builder for the experiments.
 */
struct build_stats {
    int32_t tree_nodes;       /* N: number of live nodes in the input    */
    int32_t dag_entries;      /* D: chain length after pass 1            */
    int32_t chain_entries;    /* K: chain length after pass 2            */
};

void chain_build_with_stats(const int32_t *values, int32_t n, int32_t k,
                            struct chain *out, struct build_stats *stats);

#endif

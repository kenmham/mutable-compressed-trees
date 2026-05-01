#include "trees.h"
#include "chain.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    for (int n = 4; n <= 8; n++) {
        int32_t size;
        int32_t *tree = nqueens_search_tree(n, &size);

        int32_t live = 0;
        for (int32_t i = 0; i < size; i++)
            if (tree[i] != CHAIN_NULL_VALUE)
                live++;

        printf("n=%d  array_size=%d  live_nodes=%d\n", n, size, live);
        free(tree);
    }
    return 0;
}

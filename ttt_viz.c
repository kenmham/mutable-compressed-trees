#include "chain.h"
#include "builder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Visualize the chain representation of a tic-tac-toe game tree.
 * Depth-limited to keep the output readable.
 *
 * - NODE entries:      blue boxes showing the board state
 * - REFERENCE entries: orange boxes with arrow to the referenced entry
 * - UNIFORM entries:   green boxes showing value + height
 */

#define K 9
#define X_VAL  1
#define O_VAL -1
#define MAX_DEPTH 3

static int check_win(const int *b)
{
    static const int L[8][3] = {
        {0,1,2},{3,4,5},{6,7,8},
        {0,3,6},{1,4,7},{2,5,8},
        {0,4,8},{2,4,6}
    };
    for (int i = 0; i < 8; i++) {
        int s = b[L[i][0]] + b[L[i][1]] + b[L[i][2]];
        if (s == 3 || s == -3) return 1;
    }
    return 0;
}

/* BUILD TREE */

static int32_t *tree;
static int32_t  tree_cap;
static int32_t  tree_max;

static void grow(int32_t need)
{
    if (need > tree_max) tree_max = need;
    while (tree_cap <= need) {
        int32_t old = tree_cap;
        tree_cap *= 2;
        tree = realloc(tree, tree_cap * sizeof(int32_t));
        for (int32_t i = old; i < tree_cap; i++)
            tree[i] = CHAIN_NULL_VALUE;
    }
}

static void build_tree(int32_t idx, int *board, int depth)
{
    if (depth >= MAX_DEPTH || check_win(board)) return;
    int player = (depth % 2 == 0) ? X_VAL : O_VAL;
    for (int cell = 0; cell < 9; cell++) {
        if (board[cell] != 0) continue;
        int32_t child = K * idx + 1 + cell;
        grow(child);
        tree[child] = cell;
        board[cell] = player;
        if (!check_win(board))
            build_tree(child, board, depth + 1);
        board[cell] = 0;
    }
}

/* RECONSTRUCT BOARD STATE */

static void reconstruct_board(int32_t addr, int *board)
{
    memset(board, 0, 9 * sizeof(int));
    if (addr == 0) return;

    /* Walk to root, collecting moves */
    int32_t path[64];
    int depth = 0;
    int32_t a = addr;
    while (a > 0) {
        path[depth++] = a;
        a = (a - 1) / K;
    }
    /* Replay from root */
    for (int d = depth - 1; d >= 0; d--) {
        int cell = tree[path[d]]; /* cell played */
        int player = ((depth - 1 - d) % 2 == 0) ? X_VAL : O_VAL;
        board[cell] = player;
    }
}

static void board_label(char *buf, const int *b)
{
    char *p = buf;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            int v = b[r * 3 + c];
            *p++ = (v == X_VAL) ? 'X' : (v == O_VAL) ? 'O' : '.';
            if (c < 2) *p++ = ' ';
        }
        if (r < 2) { *p++ = '\\'; *p++ = 'n'; }
    }
    *p = '\0';
}

/* EMIT DOT */

static void emit_dot(FILE *f, const struct chain *c)
{
    fprintf(f, "digraph chain {\n");
    fprintf(f, "  rankdir=TB;\n");
    fprintf(f, "  node [fontname=\"Courier\", fontsize=9];\n");
    fprintf(f, "  edge [fontsize=8];\n\n");

    int32_t n = c->length;

    for (int32_t i = 0; i < n; i++) {
        const struct entry *e = &c->entries[i];
        int32_t addr = entry_addr(e);
        uint32_t type = entry_type(e);

        if (type == ENTRY_NODE) {
            int board[9];
            reconstruct_board(addr, board);
            char lbl[64];
            board_label(lbl, board);
            fprintf(f, "  e%d [shape=box, label=\"#%d addr=%d\\n%s\\nval=%d\", "
                       "style=filled, fillcolor=lightblue];\n",
                    i, i, addr, lbl, e->value);
        } else if (type == ENTRY_REFERENCE) {
            fprintf(f, "  e%d [shape=box, label=\"#%d REF\\naddr=%d\", "
                       "style=filled, fillcolor=orange];\n",
                    i, i, addr);
            /* Arrow to the referenced entry */
            fprintf(f, "  e%d -> e%d [style=dashed, color=red, "
                       "label=\"ref\"];\n", i, e->pointer);
        } else if (type == ENTRY_UNIFORM) {
            fprintf(f, "  e%d [shape=box, label=\"#%d UNIFORM\\naddr=%d\\n"
                       "val=%d h=%d\", style=filled, fillcolor=lightgreen];\n",
                    i, i, addr, e->value, e->height);
        }
    }

    /* Tree edges: connect entries that have parent-child address relationships */
    for (int32_t i = 0; i < n; i++) {
        int32_t addr_i = entry_addr(&c->entries[i]);
        if (addr_i == 0) continue;
        int32_t parent_addr = (addr_i - 1) / K;

        /* Find the entry that covers parent_addr (last one in chain order) */
        for (int32_t j = i - 1; j >= 0; j--) {
            int32_t addr_j = entry_addr(&c->entries[j]);
            uint32_t type_j = entry_type(&c->entries[j]);

            if (type_j == ENTRY_NODE && addr_j == parent_addr) {
                int cell = (addr_i - 1) % K;
                fprintf(f, "  e%d -> e%d [label=\"c%d\"];\n", j, i, cell);
                break;
            }
            if (type_j == ENTRY_REFERENCE && addr_j == parent_addr) {
                int cell = (addr_i - 1) % K;
                fprintf(f, "  e%d -> e%d [label=\"c%d\"];\n", j, i, cell);
                break;
            }
            if (type_j == ENTRY_UNIFORM && addr_j == parent_addr) {
                int cell = (addr_i - 1) % K;
                fprintf(f, "  e%d -> e%d [label=\"c%d\"];\n", j, i, cell);
                break;
            }
        }
    }

    fprintf(f, "}\n");
}

int main(void)
{
    tree_cap = 1024;
    tree = malloc(tree_cap * sizeof(int32_t));
    for (int32_t i = 0; i < tree_cap; i++) tree[i] = CHAIN_NULL_VALUE;
    tree_max = 0;
    tree[0] = 0;

    int board[9] = {0};
    build_tree(0, board, 0);

    int32_t size = tree_max + 1;
    int32_t live = 0;
    for (int32_t i = 0; i < size; i++)
        if (tree[i] != CHAIN_NULL_VALUE) live++;

    printf("Tree: array_size=%d  live=%d\n", size, live);

    struct chain c;
    struct build_stats s;
    chain_build_with_stats(tree, size, K, &c, &s);
    printf("Chain: N=%d  D=%d  K=%d\n", s.tree_nodes, s.dag_entries, s.chain_entries);

    FILE *f = fopen("ttt_chain.dot", "w");
    emit_dot(f, &c);
    fclose(f);

    printf("Wrote ttt_chain.dot\n");
    printf("Render: dot -Tpng ttt_chain.dot -o ttt_chain.png\n");

    chain_free(&c);
    free(tree);
    return 0;
}

#ifndef CHAIN_H
#define CHAIN_H

#include <stdint.h>

/*
 * Packed 12-byte entry.
 *
 *   type_addr: top 2 bits = entry type, bottom 30 bits = address.
 *              Supports up to 1B nodes.
 *   value:     NODE and UNIFORM value.  Unused for REFERENCE.
 *   payload:   REFERENCE: pointer (index into chain).
 *              UNIFORM:   height.
 *
 * k-ary heap layout: children of node i are at k*i+1 through k*i+k.
 */

#define ENTRY_NODE      0u
#define ENTRY_REFERENCE 1u
#define ENTRY_UNIFORM   2u

#define ADDR_MASK 0x3FFFFFFFu
#define TYPE_SHIFT 30

struct entry {
    uint32_t type_addr;
    int32_t  value;
    union {
        int32_t pointer;
        int32_t height;
    };
};

/* Accessors */
static inline uint32_t entry_type(const struct entry *e)
{
    return e->type_addr >> TYPE_SHIFT;
}

static inline int32_t entry_addr(const struct entry *e)
{
    return (int32_t)(e->type_addr & ADDR_MASK);
}

static inline void entry_set(struct entry *e, uint32_t type, int32_t addr)
{
    e->type_addr = (type << TYPE_SHIFT) | ((uint32_t)addr & ADDR_MASK);
}

struct chain {
    struct entry *entries;
    int32_t       length;
    int32_t       capacity;
    int32_t       k;         /* branching factor */
};

#define CHAIN_INIT_CAP 1024
#define CHAIN_NULL_VALUE INT32_MIN

/* Lifecycle */
void chain_init(struct chain *c, int32_t k);
void chain_free(struct chain *c);

/* Append entries (§2) */
void chain_append_node(struct chain *c, int32_t address, int32_t value);
void chain_append_ref(struct chain *c, int32_t address, int32_t pointer);
void chain_append_uniform(struct chain *c, int32_t address, int32_t value,
                          int32_t height);

/* Mutation (§2.2): append a node entry that overrides address */
void chain_mutate(struct chain *c, int32_t address, int32_t value);

/* Resolution (§2.1): resolve the value at address. Returns CHAIN_NULL_VALUE
   if the address is not covered by any entry. */
int32_t chain_resolve(const struct chain *c, int32_t address);

/* Heap-layout helpers (k-ary) */
int  address_is_descendant(int32_t query, int32_t root, int32_t k);
int  address_depth_under(int32_t query, int32_t root, int32_t k);

#endif

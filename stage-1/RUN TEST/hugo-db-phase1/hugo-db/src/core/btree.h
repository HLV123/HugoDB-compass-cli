/* btree.h — In-memory B-tree (Phase 2, bước 1)
 */
#ifndef HUGO_BTREE_H
#define HUGO_BTREE_H

#include <stdint.h>
#include <stddef.h>

#ifndef BTREE_T
#define BTREE_T 4   
#endif

#define BTREE_MAX_KEYS     (2 * BTREE_T - 1)
#define BTREE_MIN_KEYS     (BTREE_T - 1)
#define BTREE_MAX_CHILDREN (2 * BTREE_T)

typedef uint64_t btree_key_t;
typedef uint64_t btree_val_t;

typedef struct BTreeNode {
    int               num_keys;
    int               is_leaf;
    btree_key_t       keys[BTREE_MAX_KEYS];
    btree_val_t       values[BTREE_MAX_KEYS];          
    struct BTreeNode *children[BTREE_MAX_CHILDREN];   
} BTreeNode;

typedef struct {
    BTreeNode *root;
    size_t     count;   
} BTree;

#define BT_OK             0
#define BT_NOT_FOUND     -1
#define BT_DUP           -2 
#define BT_INVARIANT_BAD -3

BTree* btree_create(void);
void   btree_destroy(BTree *t);

int    btree_insert(BTree *t, btree_key_t k, btree_val_t v);
int    btree_search(const BTree *t, btree_key_t k, btree_val_t *out);
int    btree_delete(BTree *t, btree_key_t k);

int    btree_check_invariants(const BTree *t);
void   btree_print(const BTree *t);

#endif

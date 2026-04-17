#ifndef HUGO_DBTREE_H
#define HUGO_DBTREE_H

#include <stdint.h>
#include "page.h"
#include "btree.h"   

#define DN_ISLEAF_OFF   0
#define DN_NUMKEYS_OFF  1
#define DN_PAD_OFF      3
#define DN_KEYS_OFF     5

typedef struct {
    PageManager *pm;
} DBTree;

int dbt_init   (DBTree *t, PageManager *pm);   /* attach to existing pm */
int dbt_close  (DBTree *t);
int dbt_insert (DBTree *t, btree_key_t k, btree_val_t v);
int dbt_search (DBTree *t, btree_key_t k, btree_val_t *out);
int dbt_delete (DBTree *t, btree_key_t k);
void dbt_print (DBTree *t);
int  dbt_check_invariants(DBTree *t);

#endif

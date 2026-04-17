#ifndef HUGO_LOCK_MANAGER_H
#define HUGO_LOCK_MANAGER_H

#include <stdint.h>

#define LM_S  0
#define LM_X  1

#define LM_OK                 0
#define LM_WAIT              -1
#define LM_DEADLOCK          -2
#define LM_PHASE_VIOLATION   -3
#define LM_NOT_HELD          -4
#define LM_NOMEM             -5

typedef uint64_t lm_tx_t;
typedef uint64_t lm_res_t;

typedef struct LockHolder {
    lm_tx_t  tx;
    int      mode;
    struct LockHolder *next;
} LockHolder;

typedef struct LockWaiter {
    lm_tx_t  tx;
    int      mode;
    struct LockWaiter *next;
} LockWaiter;

typedef struct LockEntry {
    lm_res_t   resource;
    LockHolder *holders;
    LockWaiter *waiters;
    struct LockEntry *next;   
} LockEntry;

typedef struct TxState {
    lm_tx_t  tx;
    int      shrinking;      
    int      n_locks;         
    struct TxState *next;
} TxState;

#define LM_HASH_SIZE  256

typedef struct {
    LockEntry  *table[LM_HASH_SIZE];   
    TxState    *tx_states;             
} LockManager;

void lm_init   (LockManager *lm);
void lm_destroy(LockManager *lm);
int  lm_acquire(LockManager *lm, lm_tx_t tx, lm_res_t res, int mode);
int  lm_release(LockManager *lm, lm_tx_t tx, lm_res_t res);
int  lm_release_all(LockManager *lm, lm_tx_t tx);
int  lm_holds(LockManager *lm, lm_tx_t tx, lm_res_t res, int mode);
void lm_print(const LockManager *lm);

#endif

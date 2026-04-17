#ifndef HUGO_WAL_H
#define HUGO_WAL_H

#include <stdint.h>
#include <stddef.h>
#include "page.h"

#define WAL_BEGIN       1
#define WAL_COMMIT      2
#define WAL_ABORT       3
#define WAL_UPDATE      4
#define WAL_CHECKPOINT  5

#define WAL_MAX_DATA    HUGO_PAGE_DATA_SIZE   

#define WAL_HDR_SIZE    29
#define WAL_TAIL_SIZE   4   

#define WAL_OK            0
#define WAL_ERR_IO       -1
#define WAL_ERR_CHECKSUM -2
#define WAL_ERR_RANGE    -3
#define WAL_ERR_TRUNC    -4   

typedef struct {
    HugoFile *file;
    uint64_t  next_lsn;  
    uint64_t  next_tx_id; 
    uint64_t  size;      
} Wal;

typedef struct {
    uint64_t lsn;
    uint64_t tx_id;
    uint8_t  type;
    uint64_t page_id;
    uint16_t offset;
    uint16_t length;
    uint8_t  before[WAL_MAX_DATA];
    uint8_t  after[WAL_MAX_DATA];
} WalRecord;

int  wal_open  (Wal *w, const char *path);   
int  wal_close (Wal *w);
int  wal_sync  (Wal *w);                   
int  wal_truncate(Wal *w);               

int64_t wal_log_begin   (Wal *w, uint64_t tx_id);
int64_t wal_log_commit  (Wal *w, uint64_t tx_id);
int64_t wal_log_abort   (Wal *w, uint64_t tx_id);
int64_t wal_log_update  (Wal *w, uint64_t tx_id, uint64_t page_id,
                         uint16_t offset,
                         const uint8_t *before, const uint8_t *after,
                         uint16_t length);
int64_t wal_log_checkpoint(Wal *w);
uint64_t wal_new_tx_id(Wal *w);
int  wal_recover(Wal *w, PageManager *pm);
typedef struct {
    Wal      *w;
    uint64_t  offset;
    uint64_t  end;
} WalIter;

int wal_iter_init(WalIter *it, Wal *w);
int wal_iter_next(WalIter *it, WalRecord *out);   

#endif

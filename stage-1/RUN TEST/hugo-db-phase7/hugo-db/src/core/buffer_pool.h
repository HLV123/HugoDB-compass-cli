#ifndef HUGO_BUFFER_POOL_H
#define HUGO_BUFFER_POOL_H

#include <stdint.h>
#include "page.h"

#define BP_OK           0
#define BP_ERR_IO      -1
#define BP_ERR_FULL    -2  
#define BP_ERR_RANGE   -3
#define BP_ERR_NOMEM   -4

typedef struct BufferFrame {
    uint64_t   page_id;    
    HugoPage   page;
    int        dirty;
    int        pin_count;
    int        prev;        
    int        next;       
    int        in_lru;     
} BufferFrame;

typedef struct {
    PageManager  *pm;
    int           capacity;
    BufferFrame  *frames;
    int           lru_head;     
    int           lru_tail;    
    uint64_t      stat_hits;
    uint64_t      stat_misses;
    uint64_t      stat_evictions;
    uint64_t      stat_flushes;
} BufferPool;

int  bp_init    (BufferPool *bp, PageManager *pm, int capacity);
void bp_destroy (BufferPool *bp);
int  bp_get     (BufferPool *bp, uint64_t page_id, BufferFrame **out);
int  bp_put     (BufferPool *bp, BufferFrame *frame, int dirty);
int  bp_new_page(BufferPool *bp, BufferFrame **out);
int  bp_flush_all(BufferPool *bp);
void bp_print_stats(const BufferPool *bp);

#endif

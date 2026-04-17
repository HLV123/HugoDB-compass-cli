/* buffer_pool.h — LRU buffer pool cho page
 * Bao bọc (wrap) PageManager. Người dùng KHÔNG đọc/ghi page trực tiếp qua pm mà thông qua bp_get / bp_put.
 * Vòng đời của 1 page:   bp_get(bp, pid, &frame)
 *     → load page (cache miss → evict + đọc từ disk)
 *     → pin++, trả về frame để đọc/ghi dữ liệu
 *   ... sửa frame->page->data ...
 *
 *   bp_put(bp, frame, dirty) → pin--, nếu dirty=1 thì đánh dấu dirty
 *
 * Chính sách eviction:  LRU trên các frame có pin_count == 0.
 * Nếu evict frame đang dirty → flush xuống disk trước khi thay thế
 * Dùng với buffer pool nhỏ (10–64 frames) để test stress (ép evict liên tục). Production có thể dùng 1000+ frames.
 */
#ifndef HUGO_BUFFER_POOL_H
#define HUGO_BUFFER_POOL_H

#include <stdint.h>
#include "page.h"

#define BP_OK           0
#define BP_ERR_IO      -1
#define BP_ERR_FULL    -2  /* BP_ERR_FULL: tất cả frame đang bị pin, không thể evict */
#define BP_ERR_RANGE   -3
#define BP_ERR_NOMEM   -4

typedef struct BufferFrame {
    uint64_t   page_id;      /* 0 = frame trống */
    HugoPage   page;
    int        dirty;
    int        pin_count;
    /* Danh sách LRU: chỉ áp dụng cho frame có pin_count == 0 */
    int        prev;        /* index trong frames[], -1 nếu là head */
    int        next;        /* index trong frames[], -1 nếu là tail */
    int        in_lru;      /* =1 nếu đang nằm trong danh sách LRU */
} BufferFrame;

typedef struct {
    PageManager  *pm;
    int           capacity;
    BufferFrame  *frames;
    int           lru_head;     /* MRU end — index frames[] */
    int           lru_tail;     /* LRU end — sẽ evict trước */
    /* Stats */
    uint64_t      stat_hits;
    uint64_t      stat_misses;
    uint64_t      stat_evictions;
    uint64_t      stat_flushes;
} BufferPool;

int  bp_init    (BufferPool *bp, PageManager *pm, int capacity);
void bp_destroy (BufferPool *bp);

/* Lấy page vào buffer pool và pin nó.
 * Trả về frame qua *out.
 * Frame->page chứa dữ liệu; sửa xong gọi bp_put(dirty=1). */
int  bp_get     (BufferPool *bp, uint64_t page_id, BufferFrame **out);

/* Trả frame: giảm pin_count, đánh dấu dirty nếu dirty=1 */
int  bp_put     (BufferPool *bp, BufferFrame *frame, int dirty);

/* Tạo page mới:
 *   - alloc page_id qua PageManager
 *   - lấy frame và pin
 *   - KHÔNG đọc từ disk (vì page chưa có dữ liệu)
 * Caller sẽ fill data rồi gọi bp_put(dirty=1). */
int  bp_new_page(BufferPool *bp, BufferFrame **out);

/* Flush toàn bộ dirty pages xuống disk + fsync */
int  bp_flush_all(BufferPool *bp);

/* Thống kê — phục vụ debug */
void bp_print_stats(const BufferPool *bp);

#endif

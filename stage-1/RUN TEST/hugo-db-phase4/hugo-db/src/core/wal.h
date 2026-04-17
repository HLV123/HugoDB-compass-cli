/* wal.h — Write-Ahead Log (WAL)
 * Mục đích WAL (Write-Ahead Log) dùng để đảm bảo:
 *  - Durability (D): dữ liệu không bị mất khi crash
 *  - Atomicity (A): transaction hoặc hoàn toàn thành công, hoặc rollback
 * Nguyên tắc cốt lõi → Mọi thay đổi phải được ghi vào WAL TRƯỚC khi ghi xuống data file
 * Format WAL Record (độ dài biến đổi): Mỗi record có layout:
 *   [0..7]   lsn          (u64, Big Endian)       → Log Sequence Number (tăng dần, duy nhất)
 *   [8..15]  tx_id        (u64)                   → ID của transaction
 *   [16]     type         (u8)                    → loại record:   WAL_BEGIN / WAL_COMMIT / WAL_ABORT / WAL_UPDATE / WAL_CHECKPOINT
 *   [17..24] page_id      (u64)                   → page bị ảnh hưởng (nếu là UPDATE)
 *   [25..26] offset       (u16)                   → vị trí byte trong page
 *   [27..28] length       (u16)                   → số byte dữ liệu bị thay đổi
 *   [29..]   before_image (length bytes)          → dữ liệu trước khi update (dùng cho UNDO)
 *   [...]    after_image  (length bytes)          → dữ liệu sau khi update (dùng cho REDO)
 *   [...]    checksum     (u32)                   → CRC32 của toàn bộ record (với field checksum = 0 khi tính)
 * Tổng kích thước record:                 WAL_HDR_SIZE (29) + 2*length + WAL_TAIL_SIZE (4)
 * Quy trình ghi dữ liệu (WAL Protocol): 
 * Khi update 1 page:
 *   1. wal_log_update(...)  → ghi BEFORE + AFTER vào WAL
 *   2. wal_sync(...)        → flush WAL xuống disk (fsync)
 *   3. ghi data page xuống disk
 * Nếu crash xảy ra:
 *   - Nếu WAL đã sync → có thể REDO
 *   - Nếu chưa sync → thay đổi bị bỏ
 * Crash Recovery
 * Sau khi restart:   wal_recover(wal, pm)
 * Thực hiện:
 *   - Scan log từ đầu
 *   - REDO các transaction đã COMMIT
 *   - UNDO các transaction chưa COMMIT (loser)
 * Ngoài ra:
 *   - Nếu record cuối bị cắt (truncated) → dừng đọc tại đó
 *   - Nếu checksum sai → coi record đó invalid
 */

#ifndef HUGO_WAL_H
#define HUGO_WAL_H

#include <stdint.h>
#include <stddef.h>
#include "page.h"

/* Các loại WAL record*/
#define WAL_BEGIN       1   /* bắt đầu transaction */
#define WAL_COMMIT      2   /* commit transaction */
#define WAL_ABORT       3   /* abort transaction */
#define WAL_UPDATE      4   /* update dữ liệu page */
#define WAL_CHECKPOINT  5   /* checkpoint (chưa dùng nhiều) */

/* Kích thước tối đa dữ liệu trong 1 record (<= 1 page) */
#define WAL_MAX_DATA    HUGO_PAGE_DATA_SIZE

/* Kích thước header / tail*/
#define WAL_HDR_SIZE    29  /* phần cố định trước images */
#define WAL_TAIL_SIZE   4   /* checksum */

/*Mã lỗi */
#define WAL_OK            0
#define WAL_ERR_IO       -1   /* lỗi đọc/ghi file */
#define WAL_ERR_CHECKSUM -2   /* checksum sai → record bị corrupt */
#define WAL_ERR_RANGE    -3   /* dữ liệu vượt giới hạn */
#define WAL_ERR_TRUNC    -4   /* record bị cắt giữa chừng (crash) */

/*Cấu trúc WAL chính*/
typedef struct {
    HugoFile *file;
    uint64_t  next_lsn;     /* LSN sẽ cấp cho record tiếp theo */
    uint64_t  next_tx_id;   /* tx_id sẽ cấp cho transaction mới */
    uint64_t  size;         /* kích thước log hiện tại
                              → cũng là offset để append record mới */
} Wal;

/* WAL Record (khi load lên RAM)*/
typedef struct {
    uint64_t lsn;
    uint64_t tx_id;
    uint8_t  type;
    uint64_t page_id;
    uint16_t offset;
    uint16_t length;
    /* Dữ liệu phục vụ REDO / UNDO */
    uint8_t  before[WAL_MAX_DATA];
    uint8_t  after[WAL_MAX_DATA];

} WalRecord;

/* Lifecycle WAL*/
/* Mở WAL (tạo nếu chưa có) */
int  wal_open  (Wal *w, const char *path);

/* Đóng WAL */
int  wal_close (Wal *w);

/* Flush WAL xuống disk (fsync) */
int  wal_sync  (Wal *w);

/* Reset WAL (sau checkpoint) */
int  wal_truncate(Wal *w);

/* Ghi log (append) trả về : >0  → LSN của record vừa ghi ; <0  → lỗi*/
int64_t wal_log_begin   (Wal *w, uint64_t tx_id);
int64_t wal_log_commit  (Wal *w, uint64_t tx_id);
int64_t wal_log_abort   (Wal *w, uint64_t tx_id);
int64_t wal_log_update  (Wal *w, uint64_t tx_id,
                         uint64_t page_id,
                         uint16_t offset,
                         const uint8_t *before,
                         const uint8_t *after,
                         uint16_t length);
int64_t wal_log_checkpoint(Wal *w);

/* Sinh transaction ID luôn tăng dần ,không reuse*/
uint64_t wal_new_tx_id(Wal *w);

/* Recovery áp dụng WAL lên data file: REDO committed transactions, UNDO loser transactions*/
int  wal_recover(Wal *w, PageManager *pm);

/* Iterator (đọc WAL tuần tự)
 * Dùng cho: Recovery, Debug / test
 * offset: vị trí hiện tại trong file
 * end: giới hạn đọc (logical end của WAL)
 */
typedef struct {
    Wal      *w;
    uint64_t  offset;
    uint64_t  end;
} WalIter;

/* Khởi tạo iterator */
int wal_iter_init(WalIter *it, Wal *w);

/* Đọc record tiếp theo
 *  - WAL_OK         → thành công
 *  - WAL_ERR_TRUNC  → hết log hoặc gặp truncated record
 *  - khác           → lỗi
 */
int wal_iter_next(WalIter *it, WalRecord *out);
#endif
/* wal.c — Write-Ahead Log (WAL)
 * Ý tưởng chính:
 *  - WAL là file append-only (chỉ ghi thêm, không sửa giữa file)
 *  - Mỗi record được build thành buffer hoàn chỉnh → ghi xuống file
 * Quy tắc WAL:
 *  - Log phải được ghi (persist) TRƯỚC khi data page được ghi xuống disk
 *  - Khi crash, recovery sẽ dựa vào WAL để khôi phục trạng thái đúng
 * Xử lý crash:
 *  - Nếu crash xảy ra giữa lúc ghi record: Có thể record bị cắt (truncated) hoặc checksum sai (corrupted)
 *  - Khi đọc WAL: Nếu đọc không đủ header → STOP, Nếu checksum sai → STOP
 *  → Record lỗi đầu tiên chính là ranh giới giữa: [log hợp lệ] | [log chưa hoàn tất]  → Mọi record trước đó được coi là valid
 */

#include "wal.h"
#include "serializer.h"
#include "checksum.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Layout của WAL record (offset trong buffer)*/
#define WR_LSN_OFF      0   /* Log Sequence Number */
#define WR_TXID_OFF     8   /* Transaction ID */
#define WR_TYPE_OFF     16  /* Loại record */
#define WR_PAGEID_OFF   17  /* Page ID */
#define WR_OFFSET_OFF   25  /* Offset trong page */
#define WR_LENGTH_OFF   27  /* Độ dài dữ liệu */
#define WR_IMAGES_OFF   29  /* Vị trí before/after image */

/* Tính kích thước record */
static size_t record_size(uint16_t length) {
    return WAL_HDR_SIZE + 2 * (size_t)length + WAL_TAIL_SIZE;
}

/* Lifecycle */
/* Mở WAL file */
int wal_open(Wal *w, const char *path) {
    w->file = hugo_open(path, HUGO_OPEN_RDWR | HUGO_OPEN_CREATE);
    if (!w->file) return WAL_ERR_IO;
    int64_t sz = hugo_size(w->file);
    if (sz < 0) {
        hugo_close(w->file);
        w->file = NULL;
        return WAL_ERR_IO;
    }
    w->size = (uint64_t)sz;

    /* Khởi tạo */
    w->next_lsn   = 1;
    w->next_tx_id = 1;

    /* Scan WAL để tìm next_lsn và next_tx_id*/
    if (sz > 0) {
        WalIter it;
        wal_iter_init(&it, w);
        WalRecord rec;
        uint64_t last_valid_offset = 0;
        int rc;
        while ((rc = wal_iter_next(&it, &rec)) == WAL_OK) {
            /* Cập nhật LSN */
            if (rec.lsn >= w->next_lsn)
                w->next_lsn = rec.lsn + 1;

            /* Cập nhật TX ID */
            if (rec.tx_id >= w->next_tx_id)
                w->next_tx_id = rec.tx_id + 1;
            last_valid_offset = it.offset;
        }

        /* Nếu gặp record lỗi → truncate logic */
        if (rc == WAL_ERR_TRUNC || rc == WAL_ERR_CHECKSUM) {
            /* Không truncate file thật ngay → chỉ set logical size → các append sau sẽ overwrite phần rác */
            w->size = last_valid_offset;
        }
    }
    return WAL_OK;
}
int wal_close(Wal *w) {
    if (!w || !w->file) return WAL_OK;
    hugo_close(w->file);
    w->file = NULL;
    return WAL_OK;
}

/* Flush WAL xuống disk */
int wal_sync(Wal *w) {
    if (hugo_sync(w->file) != HUGO_OK) return WAL_ERR_IO;
    return WAL_OK;
}

/* Reset WAL */
int wal_truncate(Wal *w) {
    w->size = 0;
    w->next_lsn = 1;
    return WAL_OK;
}

/* Sinh transaction id mới */
uint64_t wal_new_tx_id(Wal *w) {
    return w->next_tx_id++;
}

/* Append record*/
static int64_t wal_append(Wal *w, uint8_t type, uint64_t tx_id,
                         uint64_t page_id, uint16_t offset,
                         const uint8_t *before, const uint8_t *after,
                         uint16_t length) {

    if (length > WAL_MAX_DATA) return WAL_ERR_RANGE;
    size_t rsz = record_size(length);
    uint8_t *buf = (uint8_t*)malloc(rsz);
    if (!buf) return WAL_ERR_IO;
    memset(buf, 0, rsz);
    uint64_t lsn = w->next_lsn;

    /* Ghi header */
    write_u64_be(buf + WR_LSN_OFF,    lsn);
    write_u64_be(buf + WR_TXID_OFF,   tx_id);
    buf[WR_TYPE_OFF] = type;
    write_u64_be(buf + WR_PAGEID_OFF, page_id);
    write_u16_be(buf + WR_OFFSET_OFF, offset);
    write_u16_be(buf + WR_LENGTH_OFF, length);

    /* Ghi before/after image */
    if (length > 0) {
        if (before) memcpy(buf + WR_IMAGES_OFF, before, length);
        if (after)  memcpy(buf + WR_IMAGES_OFF + length, after, length);
    }

    /* Tính checksum */
    size_t crc_off = rsz - WAL_TAIL_SIZE;

    /* 4 byte cuối = 0 trước khi tính CRC */
    uint32_t crc = hugo_crc32(buf, rsz);
    write_u32_be(buf + crc_off, crc);

    /* Ghi xuống file */
    int rc = hugo_write(w->file, buf, rsz, w->size);
    free(buf);
    if (rc != HUGO_OK) return WAL_ERR_IO;
    w->size += rsz;
    w->next_lsn++;
    return (int64_t)lsn;
}

/* Wrapper các loại log */
int64_t wal_log_begin(Wal *w, uint64_t tx_id) {
    return wal_append(w, WAL_BEGIN, tx_id, 0, 0, NULL, NULL, 0);
}
int64_t wal_log_commit(Wal *w, uint64_t tx_id) {
    return wal_append(w, WAL_COMMIT, tx_id, 0, 0, NULL, NULL, 0);
}
int64_t wal_log_abort(Wal *w, uint64_t tx_id) {
    return wal_append(w, WAL_ABORT, tx_id, 0, 0, NULL, NULL, 0);
}
int64_t wal_log_update(Wal *w, uint64_t tx_id, uint64_t page_id,
                       uint16_t offset,
                       const uint8_t *before, const uint8_t *after,
                       uint16_t length) {
    return wal_append(w, WAL_UPDATE, tx_id, page_id, offset, before, after, length);
}
int64_t wal_log_checkpoint(Wal *w) {
    return wal_append(w, WAL_CHECKPOINT, 0, 0, 0, NULL, NULL, 0);
}

/* Iterator — đọc WAL tuần tự*/
int wal_iter_init(WalIter *it, Wal *w) {
    it->w = w;
    it->offset = 0;
    it->end = w->size;
    return WAL_OK;
}

int wal_iter_next(WalIter *it, WalRecord *out) {
    if (it->offset >= it->end)
        return WAL_ERR_TRUNC; /* hết log */
    /* Đọc header */
    uint8_t hdr[WAL_HDR_SIZE];
    if (it->offset + WAL_HDR_SIZE > it->end)
        return WAL_ERR_TRUNC;
    if (hugo_read(it->w->file, hdr, WAL_HDR_SIZE, it->offset) != HUGO_OK)
        return WAL_ERR_IO;
    uint16_t length = read_u16_be(hdr + WR_LENGTH_OFF);
    if (length > WAL_MAX_DATA)
        return WAL_ERR_CHECKSUM;
    size_t rsz = record_size(length);
    if (it->offset + rsz > it->end)
        return WAL_ERR_TRUNC;
    uint8_t *buf = (uint8_t*)malloc(rsz);
    if (!buf) return WAL_ERR_IO;
    if (hugo_read(it->w->file, buf, rsz, it->offset) != HUGO_OK) {
        free(buf);
        return WAL_ERR_IO;
    }

    /* Verify checksum */
    uint32_t stored = read_u32_be(buf + rsz - WAL_TAIL_SIZE);
    write_u32_be(buf + rsz - WAL_TAIL_SIZE, 0);
    uint32_t computed = hugo_crc32(buf, rsz);
    if (stored != computed) {
        free(buf);
        return WAL_ERR_CHECKSUM;
    }

    /* Parse record */
    out->lsn     = read_u64_be(buf + WR_LSN_OFF);
    out->tx_id   = read_u64_be(buf + WR_TXID_OFF);
    out->type    = buf[WR_TYPE_OFF];
    out->page_id = read_u64_be(buf + WR_PAGEID_OFF);
    out->offset  = read_u16_be(buf + WR_OFFSET_OFF);
    out->length  = length;
    if (length > 0) {
        memcpy(out->before, buf + WR_IMAGES_OFF, length);
        memcpy(out->after,  buf + WR_IMAGES_OFF + length, length);
    }
    free(buf);
    it->offset += rsz;
    return WAL_OK;
}

/* Recovery (ARIES simplified) */
static int is_committed_helper(uint64_t tx, uint64_t *arr, int n) {
    for (int i = 0; i < n; i++)
        if (arr[i] == tx) return 1;
    return 0;
}

int wal_recover(Wal *w, PageManager *pm) {
    /* PASS 1 — ANALYSIS */
    enum { MAX_TX = 4096 };
    uint64_t *seen_begin     = calloc(MAX_TX, sizeof(uint64_t));
    uint64_t *seen_committed = calloc(MAX_TX, sizeof(uint64_t));
    uint64_t *seen_aborted   = calloc(MAX_TX, sizeof(uint64_t));
    int n_begin = 0, n_committed = 0, n_aborted = 0;
    WalIter it;
    wal_iter_init(&it, w);
    WalRecord rec;
    int rc;
    while ((rc = wal_iter_next(&it, &rec)) == WAL_OK) {
        if (rec.type == WAL_BEGIN) {
            seen_begin[n_begin++] = rec.tx_id;
        } else if (rec.type == WAL_COMMIT) {
            seen_committed[n_committed++] = rec.tx_id;
        } else if (rec.type == WAL_ABORT) {
            seen_aborted[n_aborted++] = rec.tx_id;
        }
    }

    /*PASS 2 — REDO */
    wal_iter_init(&it, w);
    int redo_count = 0;
    while ((rc = wal_iter_next(&it, &rec)) == WAL_OK) {
        if (rec.type != WAL_UPDATE) continue;
        if (!is_committed_helper(rec.tx_id, seen_committed, n_committed))
            continue;
        HugoPage page;
        if (pm_read_page(pm, rec.page_id, &page) != PG_OK) {
            memset(&page, 0, sizeof(page));
            page.page_id = (uint32_t)rec.page_id;
            page.page_type = PAGE_TYPE_LEAF;
        }
        memcpy(page.data + rec.offset, rec.after, rec.length);
        pm_write_page(pm, &page);

        redo_count++;
    }

    /*PASS 3 — UNDO*/
    typedef struct {
        uint64_t page_id;
        uint16_t offset;
        uint16_t length;
        uint8_t before[WAL_MAX_DATA];
    } UndoEntry;
    UndoEntry *undos = malloc(sizeof(UndoEntry) * 100000);
    int n_undos = 0;
    wal_iter_init(&it, w);
    while ((rc = wal_iter_next(&it, &rec)) == WAL_OK) {
        if (rec.type != WAL_UPDATE) continue;
        if (is_committed_helper(rec.tx_id, seen_committed, n_committed))
            continue;
        if (is_committed_helper(rec.tx_id, seen_aborted, n_aborted))
            continue;
        undos[n_undos].page_id = rec.page_id;
        undos[n_undos].offset  = rec.offset;
        undos[n_undos].length  = rec.length;
        memcpy(undos[n_undos].before, rec.before, rec.length);
        n_undos++;
    }

    int undo_count = 0;
    for (int i = n_undos - 1; i >= 0; i--) {
        UndoEntry *u = &undos[i];
        HugoPage page;
        if (pm_read_page(pm, u->page_id, &page) != PG_OK) continue;
        memcpy(page.data + u->offset, u->before, u->length);
        pm_write_page(pm, &page);
        undo_count++;
    }

    pm_flush_header(pm);
    hugo_sync(pm->file);
    printf("  [recovery] REDO=%d, UNDO=%d\n", redo_count, undo_count);
    free(undos);
    free(seen_begin);
    free(seen_committed);
    free(seen_aborted);
    return WAL_OK;
}
/* test_phase4.c — Kiểm thử WAL & Crash Recovery (ARIES):
 *  - Kiểm tra format WAL record + serialize/deserialize
 *  - Ghi log (append) và đọc lại log (iterate)
 *  - Xác minh CRC từng record (đảm bảo không bị corruption)
 * Các kịch bản crash recovery:
 *  - REDO: WAL đã flush xuống disk nhưng data page chưa flush
 *  - UNDO: transaction chưa COMMIT (loser transaction)
 *  - Truncated log: crash xảy ra khi đang ghi record → log bị cắt
 *  Đảm bảo hệ thống phục hồi đúng theo ARIES: REDO các transaction đã commit, UNDO các transaction chưa commit
 */

#include "../src/core/page.h"
#include "../src/core/wal.h"
#include "../src/core/serializer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Biến thống kê test */
static int tests_run = 0, tests_passed = 0;

/* Macro kiểm tra điều kiện */
#define CHECK(cond, msg) do {                                       \
    tests_run++;                                                    \
    if (cond) { tests_passed++; printf("  ok  : %s\n", msg); }      \
    else      { printf("  FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__); } \
} while(0)

/* Test 1: Ghi WAL + đọc lại (append + iterate)
 *  - Ghi 1 transaction: BEGIN → UPDATE → COMMIT
 *  - Đọc lại WAL và kiểm tra thứ tự record
 */
static void test_append_iterate(void) {
    printf("\n[1] Append + iterate WAL records\n");
    const char *log = "phase4_basic.hugolog";
    remove(log); // đảm bảo file sạch
    Wal w;
    CHECK(wal_open(&w, log) == WAL_OK, "open empty WAL");
    CHECK(w.next_lsn == 1, "next_lsn = 1 cho WAL trống");
    uint64_t tx = wal_new_tx_id(&w);

    /* BEGIN */
    int64_t lsn1 = wal_log_begin(&w, tx);
    CHECK(lsn1 > 0, "log BEGIN");

    /* UPDATE */
    uint8_t before[10] = "AAAAAAAAAA";
    uint8_t after[10]  = "BBBBBBBBBB";
    int64_t lsn2 = wal_log_update(&w, tx, 5, 100, before, after, 10);
    CHECK(lsn2 == lsn1 + 1, "lsn UPDATE = BEGIN+1");

    /* COMMIT */
    int64_t lsn3 = wal_log_commit(&w, tx);
    CHECK(lsn3 == lsn2 + 1, "lsn COMMIT = UPDATE+1");
    CHECK(wal_sync(&w) == WAL_OK, "sync");

    /* Đọc lại WAL */
    WalIter it;
    wal_iter_init(&it, &w);
    WalRecord rec;
    int n = 0, types[3] = {0};
    while (wal_iter_next(&it, &rec) == WAL_OK) {
        if (n < 3) types[n] = rec.type;
        n++;
    }
    CHECK(n == 3, "iterate đủ 3 records");
    CHECK(types[0] == WAL_BEGIN &&
          types[1] == WAL_UPDATE &&
          types[2] == WAL_COMMIT,
          "thứ tự BEGIN → UPDATE → COMMIT");
    wal_close(&w);
    remove(log);
}

/* Test 2: Reopen WAL
 *  - Đóng WAL rồi mở lại
 *  - Kiểm tra next_lsn và next_tx_id có tiếp tục đúng
 */
static void test_reopen(void) {
    printf("\n[2] Reopen WAL → next_lsn / next_tx_id tiếp tục\n");
    const char *log = "phase4_reopen.hugolog";
    remove(log);

    /* Ghi trước */
    {
        Wal w;
        wal_open(&w, log);
        uint64_t tx = wal_new_tx_id(&w);
        wal_log_begin(&w, tx);
        wal_log_commit(&w, tx);
        wal_sync(&w);
        wal_close(&w);
    }

    /* Mở lại */
    {
        Wal w;
        wal_open(&w, log);
        CHECK(w.next_lsn == 3, "next_lsn = 3 sau 2 records");
        CHECK(w.next_tx_id == 2, "next_tx_id = 2 sau tx 1");
        wal_close(&w);
    }
    remove(log);
}

/* Test 3: REDO
 *  - WAL đã ghi xuống disk
 *  - Data page chưa flush
 * → Recovery phải REDO lại thay đổi
 */
static void test_redo(void) {
    printf("\n[3] Crash recovery REDO\n");
    const char *db  = "phase4_redo.hugo";
    const char *log = "phase4_redo.hugolog";
    remove(db); remove(log);

    /* Tạo DB ban đầu */
    PageManager pm;
    pm_create(&pm, db);
    uint64_t pid;
    pm_alloc_page(&pm, &pid);
    HugoPage page;
    memset(&page, 0, sizeof(page));
    page.page_id = (uint32_t)pid;
    page.page_type = PAGE_TYPE_LEAF;

    /* Fill toàn bộ page = 0xAA */
    memset(page.data, 0xAA, HUGO_PAGE_DATA_SIZE);
    pm_write_page(&pm, &page);
    pm_flush_header(&pm);

    /* Ghi WAL nhưng KHÔNG flush data page */
    Wal w;
    wal_open(&w, log);
    uint64_t tx = wal_new_tx_id(&w);
    wal_log_begin(&w, tx);
    uint8_t before[50], after[50];
    memset(before, 0xAA, 50);
    memset(after,  0xBB, 50);
    wal_log_update(&w, tx, pid, 100, before, after, 50);
    wal_log_commit(&w, tx);
    wal_sync(&w);

    /* Crash: không ghi page */
    wal_close(&w);
    pm_close(&pm);

    /* Recovery */
    pm_open(&pm, db);
    HugoPage check;
    pm_read_page(&pm, pid, &check);

    /* Trước recovery: vẫn 0xAA */
    int aa_before = 1;
    for (int i = 100; i < 150; i++)
        if (check.data[i] != 0xAA) { aa_before = 0; break; }
    CHECK(aa_before, "trước recovery: chưa REDO");
    wal_open(&w, log);
    CHECK(wal_recover(&w, &pm) == WAL_OK, "recovery OK");
    pm_read_page(&pm, pid, &check);

    /* Sau recovery: phải thành 0xBB */
    int bb_after = 1;
    for (int i = 100; i < 150; i++)
        if (check.data[i] != 0xBB) { bb_after = 0; break; }
    CHECK(bb_after, "REDO applied");
    wal_close(&w);
    pm_close(&pm);
    remove(db); remove(log);
}

/* Test 4: UNDO
 *  - Transaction ghi UPDATE + flush page
 *  - Nhưng KHÔNG COMMIT → crash
 * → Recovery phải rollback (UNDO)
 */
static void test_undo(void) {
    printf("\n[4] Crash recovery UNDO\n");
    const char *db  = "phase4_undo.hugo";
    const char *log = "phase4_undo.hugolog";
    remove(db); remove(log);
    PageManager pm;
    pm_create(&pm, db);
    uint64_t pid;
    pm_alloc_page(&pm, &pid);
    HugoPage page;
    memset(&page, 0, sizeof(page));
    page.page_id = (uint32_t)pid;
    page.page_type = PAGE_TYPE_LEAF;
    memset(page.data, 0xCC, HUGO_PAGE_DATA_SIZE);
    pm_write_page(&pm, &page);
    pm_flush_header(&pm);
    Wal w;
    wal_open(&w, log);
    uint64_t tx = wal_new_tx_id(&w);
    wal_log_begin(&w, tx);
    uint8_t before[30], after[30];
    memset(before, 0xCC, 30);
    memset(after,  0xDD, 30);
    wal_log_update(&w, tx, pid, 200, before, after, 30);
    wal_sync(&w);

    /* Flush page trước commit (tình huống nguy hiểm) */
    memset(page.data + 200, 0xDD, 30);
    pm_write_page(&pm, &page);

    /* Crash */
    wal_close(&w);
    pm_close(&pm);

    /* Recovery */
    pm_open(&pm, db);
    HugoPage check;
    pm_read_page(&pm, pid, &check);
    wal_open(&w, log);
    wal_recover(&w, &pm);
    pm_read_page(&pm, pid, &check);
    int cc_after = 1;
    for (int i = 200; i < 230; i++)
        if (check.data[i] != 0xCC) { cc_after = 0; break; }
    CHECK(cc_after, "UNDO rollback thành công");
    wal_close(&w);
    pm_close(&pm);
    remove(db); remove(log);
}

/* Test 5: Mixed (REDO + UNDO)
 *  - tx1: commit → phải REDO
 *  - tx2: chưa commit → phải UNDO
 */
static void test_mixed(void) {
    printf("\n[5] Mixed REDO + UNDO\n");
    const char *db  = "phase4_mixed.hugo";
    const char *log = "phase4_mixed.hugolog";
    remove(db); remove(log);
    PageManager pm;
    pm_create(&pm, db);

    uint64_t p1, p2;
    pm_alloc_page(&pm, &p1);
    pm_alloc_page(&pm, &p2);
    HugoPage pg;
    memset(&pg, 0, sizeof(pg));
    pg.page_type = PAGE_TYPE_LEAF;

    /* init page */
    pg.page_id = (uint32_t)p1;
    memset(pg.data, 0x11, HUGO_PAGE_DATA_SIZE);
    pm_write_page(&pm, &pg);
    pg.page_id = (uint32_t)p2;
    memset(pg.data, 0x22, HUGO_PAGE_DATA_SIZE);
    pm_write_page(&pm, &pg);
    pm_flush_header(&pm);
    Wal w;
    wal_open(&w, log);

    /* tx1 (commit) */
    uint64_t tx1 = wal_new_tx_id(&w);
    wal_log_begin(&w, tx1);
    uint8_t b[10], a[10];
    memset(b, 0x11, 10);
    memset(a, 0xFF, 10);
    wal_log_update(&w, tx1, p1, 0, b, a, 10);
    wal_log_commit(&w, tx1);

    /* tx2 (no commit) */
    uint64_t tx2 = wal_new_tx_id(&w);
    wal_log_begin(&w, tx2);
    uint8_t b2[10], a2[10];
    memset(b2, 0x22, 10);
    memset(a2, 0xEE, 10);
    wal_log_update(&w, tx2, p2, 0, b2, a2, 10);
    wal_sync(&w);

    /* Flush page p2 */
    pg.page_id = (uint32_t)p2;
    memset(pg.data, 0x22, HUGO_PAGE_DATA_SIZE);
    memset(pg.data, 0xEE, 10);
    pm_write_page(&pm, &pg);

    /* Crash */
    wal_close(&w);
    pm_close(&pm);

    /* Recovery */
    pm_open(&pm, db);
    wal_open(&w, log);
    wal_recover(&w, &pm);

    HugoPage c;
    pm_read_page(&pm, p1, &c);
    CHECK(c.data[0] == 0xFF, "tx1 → REDO");
    pm_read_page(&pm, p2, &c);
    CHECK(c.data[0] == 0x22, "tx2 → UNDO");
    wal_close(&w);
    pm_close(&pm);
    remove(db); remove(log);
}

/* Test 6: Truncated log
 *  - Giả lập crash giữa lúc ghi record
 *  - WAL bị cắt giữa chừng
 * → System vẫn đọc được phần log hợp lệ
 */
static void test_truncated(void) {
    printf("\n[6] Truncated tail\n");
    const char *log = "phase4_trunc.hugolog";
    remove(log);

    Wal w;
    wal_open(&w, log);
    uint64_t tx = wal_new_tx_id(&w);
    wal_log_begin(&w, tx);
    uint8_t b[20], a[20];
    memset(b, 1, 20);
    memset(a, 2, 20);
    wal_log_update(&w, tx, 1, 0, b, a, 20);
    wal_log_commit(&w, tx);
    wal_sync(&w);
    uint64_t valid_size = w.size;
    wal_close(&w);

    /* Ghi thêm dữ liệu rác */
    HugoFile *f = hugo_open(log, HUGO_OPEN_RDWR);
    uint8_t junk[15] = {0xFF};
    hugo_write(f, junk, 15, valid_size);
    hugo_sync(f);
    hugo_close(f);

    /* Đọc lại */
    Wal w2;
    wal_open(&w2, log);
    WalIter it;
    wal_iter_init(&it, &w2);
    WalRecord rec;
    int n = 0;
    while (wal_iter_next(&it, &rec) == WAL_OK)
        n++;
    CHECK(n == 3, "chỉ đọc record hợp lệ");
    CHECK(w2.size == valid_size, "truncate đúng vị trí");
    wal_close(&w2);
    remove(log);
}

/* Main
 */
int main(void) {
    printf("=== HUGO DB — Phase 4 Tests ===\n");
    test_append_iterate();
    test_reopen();
    test_redo();
    test_undo();
    test_mixed();
    test_truncated();
    printf("\n=== Result: %d/%d passed ===\n", tests_passed, tests_run);
    return (tests_passed == tests_run) ? 0 : 1;
}
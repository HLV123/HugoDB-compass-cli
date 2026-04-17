/* test_phase4_crash.c
 *  - Mô phỏng nhiều transaction chạy tuần tự.
 *  - Mỗi transaction thực hiện UPDATE lên 1 page (ghi 1 byte).
 *  - Sau mỗi transaction, hệ thống có thể: COMMIT (thành công), ABORT (rollback ngay), CRASH (dừng đột ngột, không commit)
 *  - Sau khi crash → chạy recovery (ARIES): REDO-áp dụng lại các transaction đã commit, UNDO-rollback các transaction chưa commit
 *  - Sau recovery, kiểm tra:
 *      + Mọi thay đổi của transaction đã commit phải tồn tại trên disk
 *      + Mọi thay đổi của transaction chưa commit phải bị rollback
 *  - Test được lặp nhiều lần với seed khác nhau → giả lập nhiều kịch bản crash
 */

#include "../src/core/page.h"
#include "../src/core/wal.h"
#include "../src/core/serializer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Cấu trúc lưu trạng thái kỳ vọng của mỗi page
 * expected_tx- tx_id của transaction COMMIT cuối cùng đã update page này
 * initial_byte- giá trị ban đầu của page (để phân biệt với update)
 * Sau recovery: page.data[0] phải phản ánh expected_tx
 */
typedef struct {
    uint64_t expected_tx;
    uint64_t initial_byte;
} PageState;

#define N_PAGES 10   /* số page trong mỗi iteration */

/* Chạy 1 iteration test với seed cụ thể
 * seed -> random reproducible, n_tx -> số transaction tối đa, verbose -> in chi tiết khi debug
 */
static int run_one_iteration(unsigned seed, int n_tx, int verbose) {
    char db[64], log[64];

    /* Tạo tên file riêng cho mỗi iteration */
    snprintf(db,  sizeof(db),  "phase4_crash_%u.hugo",    seed);
    snprintf(log, sizeof(log), "phase4_crash_%u.hugolog", seed);
    remove(db);
    remove(log);

    /* Khởi tạo database + pages */
    PageManager pm;
    pm_create(&pm, db);
    uint64_t pids[N_PAGES];
    PageState states[N_PAGES];
    HugoPage pg;
    memset(&pg, 0, sizeof(pg));
    pg.page_type = PAGE_TYPE_LEAF;

    /* Tạo N_PAGES page, init data = 0 */
    for (int i = 0; i < N_PAGES; i++) {
        pm_alloc_page(&pm, &pids[i]);
        pg.page_id = (uint32_t)pids[i];
        memset(pg.data, 0, HUGO_PAGE_DATA_SIZE);
        pg.data[0] = 0;
        pm_write_page(&pm, &pg);
        states[i].expected_tx = 0;  /* chưa có tx commit */
        states[i].initial_byte = 0;
    }
    pm_flush_header(&pm);
    hugo_sync(pm.file); /* đảm bảo DB được ghi xuống disk */

    /* Khởi tạo WAL */
    Wal w;
    wal_open(&w, log);
    srand(seed);
    int n_committed = 0;
    int n_aborted   = 0;
    int n_crashed   = 0;
    int crash_at    = -1;

    /*Chạy các transaction */
    for (int t = 0; t < n_tx; t++) {
        uint64_t tx = wal_new_tx_id(&w);
        wal_log_begin(&w, tx);

        /* Chọn random page */
        int pidx = rand() % N_PAGES;
        uint64_t page_id = pids[pidx];

        /* Đọc page hiện tại */
        HugoPage cur;
        pm_read_page(&pm, page_id, &cur);
        uint8_t before_byte = cur.data[0];

        /* Giá trị mới = tx_id (mod 256) */
        uint8_t after_byte = (uint8_t)(tx & 0xFF);
        if (after_byte == 0) after_byte = 1; /* tránh trùng với initial */

        /* Ghi WAL UPDATE */
        wal_log_update(&w, tx, page_id, 0, &before_byte, &after_byte, 1);

        /* Áp dụng update vào page (eager write) */
        cur.data[0] = after_byte;
        pm_write_page(&pm, &cur);

        /* Random outcome */
        int outcome = rand() % 100;

        if (outcome < 50) {
            /* COMMIT */
            wal_log_commit(&w, tx);
            wal_sync(&w);

            /* Cập nhật expected state */
            states[pidx].expected_tx = tx;
            n_committed++;

        } else if (outcome < 80) {
            /* ABORT */
            wal_log_abort(&w, tx);
            wal_sync(&w);

            /* rollback ngay trên page */
            cur.data[0] = before_byte;
            pm_write_page(&pm, &cur);
            n_aborted++;

        } else {
            /*CRASH, Có UPDATE nhưng KHÔNG COMMIT */
            wal_sync(&w);  /* WAL đã có update */
            crash_at = t;
            n_crashed++;
            break; /* dừng ngay */
        }
    }

    /* Tính expected byte sau recovery */
    uint8_t expected_bytes[N_PAGES];
    for (int i = 0; i < N_PAGES; i++) {
        if (states[i].expected_tx == 0) {
            expected_bytes[i] = 0;
        } else {
            uint8_t b = (uint8_t)(states[i].expected_tx & 0xFF);
            expected_bytes[i] = (b == 0) ? 1 : b;
        }
    }

    /* Giả lập crash (kill process) */
    wal_close(&w);
    pm_close(&pm);

    /* RECOVERY */
    pm_open(&pm, db);
    wal_open(&w, log);
    int rc = wal_recover(&w, &pm);
    if (rc != WAL_OK) {
        printf("    seed=%u recovery FAILED rc=%d\n", seed, rc);
        wal_close(&w);
        pm_close(&pm);
        return 0;
    }

    /* VERIFY*/
    int mismatches = 0;
    for (int i = 0; i < N_PAGES; i++) {
        HugoPage check;
        if (pm_read_page(&pm, pids[i], &check) != PG_OK) {
            mismatches++;
            continue;
        }
        if (check.data[0] != expected_bytes[i]) {
            mismatches++;
            if (verbose) {
                printf("    seed=%u page %d (pid=%llu): expected 0x%02X, got 0x%02X "
                       "(expected_tx=%llu)\n",
                       seed, i, (unsigned long long)pids[i],
                       expected_bytes[i], check.data[0],
                       (unsigned long long)states[i].expected_tx);
            }
        }
    }
    wal_close(&w);
    pm_close(&pm);
    remove(db);
    remove(log);

    /* In kết quả */
    if (verbose || mismatches > 0) {
        printf("    seed=%u: %d committed, %d aborted, %d crashed → %s\n",
               seed, n_committed, n_aborted, n_crashed,
               mismatches == 0 ? "OK" : "FAIL");
    }
    (void)crash_at;
    return mismatches == 0;
}

/* Main: Chạy nhiều iteration với seed khác nhau, nếu fail → chạy lại với verbose để debug*/
int main(int argc, char **argv) {
    int n_iter = (argc > 1) ? atoi(argv[1]) : 50;
    int n_tx   = (argc > 2) ? atoi(argv[2]) : 30;
    printf("=== Phase 4 Automated Crash Test ===\n");
    printf("Iterations=%d, txns/iter=%d\n\n", n_iter, n_tx);
    int passed = 0;
    for (int i = 0; i < n_iter; i++) {
        unsigned seed = 1000 + i;
        int ok = run_one_iteration(seed, n_tx, 0);
        if (ok) {
            passed++;
        } else {
            /* Nếu fail → chạy lại verbose để debug */
            run_one_iteration(seed, n_tx, 1);
        }
    }
    printf("\n=== %d/%d iterations passed ===\n", passed, n_iter);
    return (passed == n_iter) ? 0 : 1;
}
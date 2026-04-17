## Cấu trúc thư mục dự án

```
hugo-db/
├── src/
│   ├── core/                          ← Storage engine (C thuần)
│   │   ├── hugo_io.h                  ← File I/O abstraction API
│   │   ├── hugo_io_posix.c            ← Linux/macOS: pread/pwrite/fsync
│   │   ├── hugo_io_win.c              ← Windows: ReadFile/WriteFile OVERLAPPED + FlushFileBuffers
│   │   ├── serializer.h               ← Big-endian serialize (inline: write_u16_be, read_u32_be, ...)
│   │   ├── checksum.c                 ← CRC32 IEEE 802.3 (polynomial 0xEDB88320)
│   │   ├── checksum.h
│   │   ├── page.c                     ← Page manager: alloc/read/write 4096-byte pages + CRC verify
│   │   ├── page.h                     ← HugoHeader, HugoPage, PageManager structs + page type constants
│   │   ├── btree.c                    ← RAM B-tree (CLRS ch.18, t=4, preemptive split/merge)
│   │   ├── btree.h
│   │   ├── dbtree.c                   ← Disk B-tree (1 node = 1 page, persistent)
│   │   ├── dbtree.h
│   │   ├── buffer_pool.c              ← LRU buffer pool (pin/unpin/dirty/evict)
│   │   ├── buffer_pool.h
│   │   ├── wal.c                      ← Write-Ahead Log + ARIES crash recovery (3-pass)
│   │   ├── wal.h
│   │   ├── lock_manager.c             ← 2PL lock manager (S/X, deadlock detect, FIFO fairness)
│   │   ├── lock_manager.h
│   │   ├── collection.c               ← In-memory document collection (RAM MVP, Phase 7)
│   │   ├── collection.h
│   │   ├── disk_db.c                  ← Disk-backed database (1 doc = 1 page, META catalog, WAL)
│   │   ├── disk_db.h
│   │   ├── executor_disk.c            ← Executor cho DiskDB (scan + filter + sort + CRUD)
│   │   ├── executor_disk.h
│   │   ├── hugo_api.c                 ← JSON API bridge (DiskDB → JSON responses)
│   │   ├── hugo_api.h
│   │   ├── http_server.c              ← HTTP/1.1 server tối giản (BSD sockets / Winsock)
│   │   ├── http_server.h
│   │   ├── bulk_import.c              ← JSONL parser + stream insert
│   │   ├── bulk_import.h
│   │   ├── batch_runner.c             ← Multi-query runner + timing p50/p95/p99
│   │   ├── batch_runner.h
│   │   └── ui_html.h                  ← [auto-generated] Web UI embedded as C string
│   │
│   ├── query/                         ← HugoQL parser & executor
│   │   ├── tokenizer.c                ← String → TokenList (42 keywords, bigram merge)
│   │   ├── tokenizer.h                ← HugoTokenType enum, Token, TokenList
│   │   ├── parser.c                   ← TokenList → AST (Query struct)
│   │   ├── ast.h                      ← Value, Condition, SetOp, SortField, GroupSpec, Document, Query
│   │   ├── executor.c                 ← Executor cho RAM HugoDatabase (Phase 7 MVP)
│   │   └── executor.h                 ← HugoResult struct + result_print
│   │
│   └── cli/                           ← Binaries
│       ├── main.c                     ← hugo: CLI REPL in-memory MVP
│       ├── main_disk.c                ← hugo_disk: CLI REPL disk-backed + --import + --run
│       └── hugo_serve.c               ← hugo_serve: HTTP server + embedded Web UI
│
├── tests/
│   ├── test_phase1.c                  ← 33 tests: serializer, CRC32, page manager, 10K pages, corruption
│   ├── test_phase2.c                  ← 45 tests: B-tree insert/delete/search, property-based, invariants
│   ├── test_phase2_stress.c           ← 1M ops stress test (B-tree vs model)
│   ├── test_phase2b.c                 ← 31 tests: disk B-tree persistence, disk-vs-RAM comparison
│   ├── test_phase3.c                  ← 15 tests: buffer pool LRU, pin/evict, dirty flush, stress
│   ├── test_phase4.c                  ← 20 tests: WAL records, REDO, UNDO, mixed, truncated tail
│   ├── test_phase4_crash.c            ← 200 iterations automated crash recovery
│   ├── test_phase5.c                  ← 30 tests: lock manager 2PL, deadlock, upgrade, fairness
│   ├── test_phase6.c                  ← 89 tests: tokenizer + parser, all verbs/operators/edge cases
│   ├── test_phase7.c                  ← 35 tests: executor E2E (string → parse → execute → verify)
│   ├── test_phase8.c                  ← 36 tests: DiskDB standalone CRUD, persistence, scan
│   ├── test_phase8_exec.c             ← 20 tests: DiskDB executor E2E, cross-session, CRC tamper
│   ├── test_phase8b.c                 ← 10 tests: WAL integration, crash recovery, page corrupt REDO
│   ├── test_phase9.c                  ← 26 tests: JSON API (health, exec, errors, escape)
│   ├── test_phase10.c                 ← 35 tests: bulk import, batch runner, 10K benchmark
│   └── smoke_http.c                   ← HTTP server smoke test (health + echo endpoints)
│
├── samples/
│   ├── megadata.jsonl                 ← 5,000 docs, 16 fields, 1.2 MB (comprehensive test data)
│   ├── users.jsonl                    ← 10 docs demo nhỏ
│   ├── full_test.txt                  ← 95 queries, 12 sections (bao phủ mọi chức năng)
│   └── demo.hugoql                    ← 8 queries demo nhanh
│
├── scripts/
│   └── embed_ui.py                    ← Convert ui.html → src/core/ui_html.h (C string constant)
│
├── ui.html                            ← Web UI source (MongoDB Compass-style, 838 lines)
├── demo.hugoql                        ← Demo queries cho CLI
├── Makefile                           ← 15 test targets + 3 binaries, auto-detect Windows/POSIX
└── (docs/)                            ← Tài liệu spec (Query_Language.md, Storage_engine.md, ...)
```

---

## Thống kê codebase

```
Thư mục          Files    Lines
───────────────── ─────── ──────
src/core/           28     5,650    ← Storage engine + HTTP server + bulk ops
src/query/           6     1,345    ← Tokenizer + Parser + Executor
src/cli/             3       628    ← 3 binaries
tests/              16     3,958    ← 15 test suites + 1 smoke test
ui.html              1       838    ← Web UI (VanillaJS, Compass-style)
Makefile             1       153    ← Cross-platform build
scripts/             1        42    ← UI embed tool
samples/             4     5,365    ← Test data + queries
─────────────────────────────────
Tổng               60    17,979
C code (src+tests)        12,113
```

---

## Binaries sinh ra

```
Binary           Source              Mục đích
──────────────── ─────────────────── ─────────────────────────────────────
hugo(.exe)       main.c              CLI REPL in-memory (không persist disk)
hugo_disk(.exe)  main_disk.c         CLI REPL disk-backed + --import + --run
hugo_serve(.exe) hugo_serve.c        HTTP server + Web UI (mở browser dùng)
```

---

## File dữ liệu sinh ra khi chạy

```
File              Sinh bởi           Mô tả
───────────────── ─────────────────── ─────────────────────────────────────
mydb.hugo         hugo_disk/serve    Database file (binary, page-based, CRC32)
mydb.hugolog      hugo_disk/serve    WAL file (tự xóa khi clean close)
```

---

## Test targets (Makefile)

```
Target      Binary              Tests    Mô tả
─────────── ─────────────────── ──────── ─────────────────────────────────
test1       test_phase1          33      Foundation: page manager + CRC
test2       test_phase2          45      RAM B-tree property-based
stress2     test_phase2_stress   1M ops  B-tree stress (1 triệu operations)
test2b      test_phase2b         31      Disk B-tree persistence
test3       test_phase3          15      Buffer Pool LRU
test4       test_phase4          20      WAL + ARIES recovery
crash4      test_phase4_crash    200     Automated crash simulation
test5       test_phase5          30      Lock Manager 2PL
test6       test_phase6          89      HugoQL tokenizer + parser
test7       test_phase7          35      Executor E2E (RAM)
test8       test_phase8          36      DiskDB standalone
test8exec   test_phase8_exec     20      DiskDB executor E2E
test8b      test_phase8b         10      WAL integration + crash recovery
test9       test_phase9          26      JSON API
test10      test_phase10         35      Bulk import + batch runner
─────────── ─────────────────── ──────── ─────────────────────────────────
TOTAL                           425     + 1M stress + 200 crash iterations
```

Chạy tất cả: `make test` (Linux) hoặc `mingw32-make test` (Windows MinGW).

---

## Tiêu Chí "Không Phải Toy DB"

### Đã đạt

```
✅ kill -9 bất kỳ lúc nào → restart → committed data không mất
   WAL ghi + fsync TRƯỚC data page. ARIES 3-pass recovery.
   Test: 200 automated crash iterations, 10 integration crash tests,
   page corrupt → WAL REDO phục hồi.

✅ B-tree đúng 100% qua property-based test 1M+ operations
   CLRS chapter 18, preemptive split/merge.
   4 seeds × random insert/search/delete, verify invariants mỗi operation.
   Disk B-tree match RAM B-tree 1:1 trên 5000 ops.

✅ Mọi page có CRC32 checksum — phát hiện corruption ngay khi đọc
   Ghi: tính CRC32 trước khi write. Đọc: verify, trả PG_ERR_CHECKSUM nếu sai.
   Test: flip 1 bit → detect, tamper doc page → scan skip, 10K pages 0 failures.

✅ File format có magic number + version — không mở nhầm file
   Magic 0x48554755 (4 bytes), version u16 = 1.
   Mở file sai magic → PG_ERR_MAGIC. Version sai → PG_ERR_VERSION.

✅ CLI chạy được trên cả Windows (PowerShell, MinGW) và Linux
   Makefile auto-detect OS → chọn hugo_io_win.c hoặc hugo_io_posix.c.
   HugoTokenType renamed tránh clash Windows SDK winnt.h.
   UTF-8 output via SetConsoleOutputCP(65001).
   Verified: tất cả 15 test targets pass trên Windows MinGW gcc 15.2.0.

✅ GUI có table view + query panel + document browser hoạt động ổn định
   Web UI nhúng trong binary, mở browser http://127.0.0.1:7777.
   5 tabs: Overview / Documents / Query / Batch / Import.
   MongoDB Compass-style: sidebar collection tree, pagination, sort, filter.
   Drag-drop import JSONL, batch query với p50/p95/p99 timing.

✅ Error handling đầy đủ — không crash, trả về error code rõ ràng
   CLI: "err CODE \"message\"". HTTP: {"ok":false,"err_code":"...","err_msg":"..."}.
   Unknown verb, missing collection, doc too large, parse error, IO error —
   tất cả trả lỗi có ý nghĩa, không abort/segfault.

✅ WAL write ordering đúng theo spec ARIES
   Thứ tự bắt buộc: WAL record → fsync log → ghi data page.
   Không bao giờ ghi data page trước khi WAL synced.
   Bug found + fixed: MAX_TX overflow, page_count stale, aborted tx UNDO sai.

✅ Byte-level serialization — không bao giờ fwrite(&struct)
   Big-endian cố định, cross-platform reproducible binary file.
   File .hugo tạo trên Windows đọc được trên Linux và ngược lại.

✅ 2PL Lock Manager với deadlock detection
   S/X conflict matrix, lock upgrade, FIFO fairness.
   Wait-for graph DFS detect 2-way + 3-way+ cycles.
   30 tests bao gồm stress 1000 random ops.
```

### Đã đạt một phần

```
⚠️ Concurrent reads/writes đúng, không race condition
   Lock Manager built + tested standalone (30 tests).
   Chưa tích hợp vào DiskDB executor — hiện tại single-user, auto-commit per op.
   Khi tích hợp: mỗi query acquire locks → execute → release → đúng 2PL.

⚠️ Buffer Pool tích hợp
   Buffer Pool built + tested standalone (15 tests, stress 10K ops).
   DiskDB hiện đọc/ghi trực tiếp qua PageManager, chưa qua Buffer Pool.
   Khi tích hợp: cache hot pages, giảm disk I/O, tăng throughput.

⚠️ Benchmark insert/read/scan trong 2–5x so với SQLite
   Chưa chạy benchmark chính thức vs SQLite.
   Throughput hiện tại: import 3,400 docs/s, query avg 9ms trên 5000-doc DB.
   (Chậm hơn SQLite do fsync per WAL record — batch commit sẽ cải thiện đáng kể.)
```

### Chưa đạt (cần thêm development)

```
❌ Aggregation pipeline (gomail + pou/sep/awr/mie/maf)
   Parser sẵn sàng, executor chưa implement.

❌ Secondary indexes (madecoidu) — scan hiện tại là full collection scan
   B-tree engine sẵn sàng trên disk, chưa gắn vào query executor.

❌ Multi-database (usf) — hiện tại 1 file = 1 database

❌ Real transaction scope (ginan/cometi/tulaberk)
   Hiện tại auto-commit. Cần: tx begin → acquire locks → batch ops → commit/abort.

❌ Document > 4077 bytes (overflow pages)

❌ Free list page reuse (deleted doc pages không reclaim)
```

---

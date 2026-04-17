## Lộ Trình Phát Triển — HUGO DB

---

### Phase 1 — Foundation (Page Manager + CRC + I/O) ✅

```
[x] Thiết kế HugoHeader struct: magic 0x48554755, version, page_size 4096, page_count, root_page, free_list, checksum
[x] Serializer big-endian: write_u16_be / write_u32_be / write_u64_be + read tương ứng (serializer.h, inline functions)
[x] hugo_io abstraction layer: hugo_open / hugo_read / hugo_write / hugo_sync / hugo_close
[x] 2 implementation: hugo_io_posix.c (pread/pwrite/fsync) + hugo_io_win.c (ReadFile/WriteFile OVERLAPPED + FlushFileBuffers)
[x] Makefile auto-detect OS: ifeq ($(OS),Windows_NT) chọn hugo_io_win.c, ngược lại hugo_io_posix.c
[x] PageManager: pm_create (init header + magic + checksum), pm_open (verify magic + CRC), pm_close (flush header)
[x] pm_alloc_page: append page, increment page_count, return page_id
[x] pm_read_page / pm_write_page: serialize 4096-byte buffer, CRC32 verify khi đọc
[x] page_serialize: fill page_id + page_type + num_keys vào header, tính CRC32 (với checksum field = 0), ghi checksum
[x] page_deserialize: đọc buffer, verify CRC32, trả lỗi PG_ERR_CHECKSUM nếu sai
[x] CRC32 implementation: IEEE 802.3 polynomial 0xEDB88320, lookup table 256 entries
[x] Test: 33/33 passed
    - Serializer round-trip: u16/u32/u64 BE byte order, max values, magic literal
    - CRC32 known vectors: empty → 0, "a" → 0xE8B7BE43, "123456789" → 0xCBF43926
    - DB header create/reopen: magic, version, page_size, page_count persist
    - Reject file wrong magic
    - 10,000 pages write/read/verify: 0 CRC failures, 0 content mismatches, ~60K pages/s write, ~90K pages/s read
    - Corruption detection: 1-bit flip → CRC mismatch detected
```

---

### Phase 2 — RAM B-tree ✅

```
[x] B-tree CLRS chapter 18: min degree t = BTREE_T = 4 (configurable)
[x] Max keys per node: 2t - 1 = 7. Min keys: t - 1 = 3 (trừ root)
[x] Preemptive split khi insert (split trước khi descend — single-pass, không backtrack)
[x] Preemptive merge/rotate khi delete (borrow from sibling hoặc merge trước khi descend)
[x] btree_insert: duplicate rejected
[x] btree_search: binary search trong node → O(log_t N)
[x] btree_delete: handle 6 cases (leaf / internal with predecessor / successor / merge)
[x] btree_count: traverse đếm tổng keys
[x] btree_check_invariants: verify root keys, internal min/max, sorted, all leaves cùng depth
[x] ASCII visualizer: in cây ra terminal
[x] Bug found + fixed: node_search descend sai child khi key match tại internal node → fix return value trực tiếp
[x] Test: 45/45 passed
    - Basic insert/search/delete
    - Split root: 2t inserts → root thành internal
    - Ascending insert 1000 keys (worst case for split)
    - Descending insert
    - Delete all keys → tree empty
    - Property-based: 2000 random ops × 3 seeds + 10000 ops × 1 seed, verify invariants + khớp model
[x] Stress test: 1,000,000 ops (500K insert, 250K search, 250K delete), 0 invariant fails, 0 divergences
```

---

### Phase 2.b — Disk B-tree ✅

```
[x] dbtree.c: mỗi B-tree node = 1 page (4096 bytes) trong file .hugo
[x] Con trỏ giữa nodes = page_id (uint64), không phải RAM pointer
[x] Node layout trong page.data: is_leaf (u8) + num_keys (u16 BE) + keys[] + values[] + children[]
[x] Root page_id lưu trong HugoHeader.root_page. Cây rỗng = root_page 0
[x] dbt_insert / dbt_search / dbt_delete / dbt_count / dbt_check_invariants
[x] Persistence: close file → reopen → data còn nguyên
[x] Test: 31/31 passed
    - Basic disk insert/search/delete
    - Persistence: close + reopen → 100 keys verify
    - Ascending insert 500 keys
    - Delete + close + reopen → deletion persist
    - Property-based: disk tree vs RAM tree comparison (500 / 2000 / 5000 ops)
```

---

### Phase 3 — Buffer Pool ✅

```
[x] BufferPool struct: capacity frames, LRU doubly-linked list
[x] BufferFrame: page_id, HugoPage, dirty flag, pin_count, LRU prev/next pointers
[x] bp_init / bp_destroy
[x] bp_get: cache hit → return frame, pin++; cache miss → evict LRU (pin=0) + read disk
[x] bp_put: pin--, mark dirty if needed, thêm vào LRU list nếu pin_count == 0
[x] bp_new_page: alloc page_id qua pm, get frame, pin, không đọc disk
[x] bp_flush_all: ghi tất cả dirty frames xuống disk + fsync
[x] Dirty page eviction: flush xuống disk trước khi reuse frame
[x] BP_ERR_FULL: tất cả frames pinned → trả lỗi thay vì corrupt
[x] Stats: hits, misses, evictions, flushes
[x] Test: 15/15 passed
    - Cache hit/miss
    - Pinned page KHÔNG bị evict
    - Dirty page flush trước evict
    - flush_all + close + reopen → data còn nguyên
    - Stress: 10k get/put trên 100 page với BP=8 (hit_rate ~8.2%)
    - Full pinned → BP_ERR_FULL → unpin → bp_new_page OK
```

---

### Phase 4 — WAL + ARIES Crash Recovery ✅

```
[x] WAL record format: lsn (u64) + tx_id (u64) + type (u8) + page_id (u64) + offset (u16) + length (u16) + before_image + after_image + checksum (u32)
[x] Record types: BEGIN=1, COMMIT=2, ABORT=3, UPDATE=4, CHECKPOINT=5
[x] wal_open / wal_close / wal_sync / wal_truncate
[x] wal_log_begin / wal_log_update / wal_log_commit / wal_log_abort
[x] wal_new_tx_id: auto-increment transaction ID
[x] WalIter + wal_iter_next: iterate records, detect truncated tail (crash giữa write)
[x] wal_recover: ARIES 3-pass algorithm
    - Pass 1 Analysis: scan log, phân loại committed / aborted / loser
    - Pass 2 REDO: apply after_image cho committed tx
    - Pass 3 UNDO: apply before_image cho loser tx (có BEGIN không có COMMIT/ABORT)
[x] Aborted tx KHÔNG undo (ứng dụng đã tự rollback trước ABORT)
[x] Dynamic MAX_TX: grow array thay vì hardcoded 4096 (fix bug bulk import 10k+ docs)
[x] Page count extend: WAL tham chiếu page ngoài header.page_count → extend thay vì skip (fix crash trước flush header)
[x] Test: 20/20 functional + 200/200 automated crash iterations
    - Append + iterate WAL records
    - Reopen → next_lsn / next_tx_id tiếp tục
    - REDO: WAL committed nhưng page chưa ghi → recovery ghi lại
    - UNDO: WAL có BEGIN+UPDATE không COMMIT → recovery rollback
    - Mixed: tx1 commit (REDO) + tx2 uncommitted (UNDO)
    - Truncated tail: crash giữa write record → detect + skip
    - Automated crash: 200 iterations, random 50 tx/iter, random crash point
```

---

### Phase 5 — Lock Manager + 2PL ✅

```
[x] Lock modes: LM_S (Shared, read) + LM_X (Exclusive, write)
[x] Conflict matrix: S/S = OK, S/X = WAIT, X/S = WAIT, X/X = WAIT
[x] 2PL phase rule: Growing (acquire only) → Shrinking (release only), vi phạm → LM_PHASE_VIOLATION
[x] Lock upgrade: S → X trên cùng resource, block nếu có S khác
[x] FIFO fairness: waiter X trước block waiter S sau (tránh starvation)
[x] Deadlock detection: wait-for graph, DFS tìm cycle, detect 2-way + 3-way+ cycles
[x] lm_acquire: return LM_OK / LM_WAIT / LM_DEADLOCK / LM_PHASE_VIOLATION
[x] lm_release / lm_release_all: release → grant queued waiters
[x] Test: 30/30 passed
    - Conflict matrix S/S, S/X, X/S, X/X
    - 10 tx cùng giữ S
    - Re-acquire idempotent + upgrade S→X
    - Upgrade block khi có S khác
    - FIFO fairness
    - Deadlock 2-way + 3-way cycle
    - KHÔNG false positive deadlock khi chỉ wait đơn giản
    - 2PL phase violation
    - release_all → waiters granted
    - Stress: 1000 random ops
```

---

### Phase 6 — HugoQL Parser ✅

```
[x] Tokenizer: string → TokenList, case-insensitive keywords, case-sensitive identifiers
[x] Token types: 15 verbs + 17 operators + 5 clauses + literals (NUM, STR, BOOL) + symbols ({, }, :, ,)
[x] HugoTokenType enum: renamed từ TokenType để tránh clash với Windows SDK winnt.h
[x] Bigram handling: "orange" + "bi" → TOK_ORANGE_BI, "gremb" + "bi" → TOK_GREMB_BI (merge pass sau scan)
[x] Parser: TokenList → Query AST
[x] AST: Query { verb, collection, haar (Condition tree), set_ops ($quy/$don/$loi), payload (Document literal), orange_bi (SortField list), lime, skopan, gremb_bi (GroupSpec) }
[x] Condition tree: COND_CMP | COND_AND | COND_OR | COND_NOT | COND_EXISTS
[x] Document literal: { key: value, key: value } → KVPair linked list
[x] Sort spec: orange bi field1 asc, field2 desc → SortField linked list
[x] Error handling: error message trong Query.error, không crash
[x] Test: 89/89 passed
    - Tokenizer: basic, haar + operators, bigram, JSON-like doc, all 15 verbs, case insensitive
    - Parser: funden, haar, compound $vand, orange bi + lime + skopan, $xau, $tntt
    - Parser: vietinfo + document literal, cochin + $quy/$don, demlet, madeco/delco/madecoidu/delecoidu
    - Parser: gomail + gremb bi + agg funcs, ginan/cometi/tulaberk, usf/skill/exepanus
    - Parser: multi-field sort, error cases (empty, unknown verb, unknown operator)
```

---

### Phase 7 — Executor + CLI REPL ✅

```
[x] Collection store (in-memory MVP): HugoDatabase → collections[] → Document* array
[x] doc_clone / doc_free / doc_get_field / doc_set_field
[x] Executor: Query AST → HugoDatabase calls → HugoResult
[x] Verbs: funden (haar + orange bi + lime + skopan), vietinfo (single doc, auto-assign id), cochin ($quy), demlet, madeco, delco, skill
[x] Condition evaluation: $bg, $kc, $lh, $bh, $lhb, $bhb, $xau (substring), $tntt (exists)
[x] Compound: $vand, $vor
[x] Sort: qsort with SortField chain, multi-field
[x] ginan/cometi/tulaberk: parse OK, no-op (single-user MVP)
[x] Persistence: db_save / db_load (custom binary format: magic + collections + docs serialize BE)
[x] REPL (main.c): prompt hugo>, fgets input, meta commands \help \q \timing \open \save \close
[x] UTF-8 Windows: SetConsoleOutputCP(65001)
[x] Result formatter: "ok [data]" / "err [code] [message]"
[x] Test: 35/35 passed
    - E2E: string → tokenize → parse → execute → verify
    - Insert + find, haar filter, $xau, $tntt, sort + limit + skip
    - Update, delete, collection ops, persistence save + load, error cases
    - Case insensitive verbs + case sensitive collection names
```

---

### Phase 8 — Disk-Backed Database ✅

#### Phase 8.a — DiskDB Engine

```
[x] DiskDB struct: PageManager + DiskColl array + WAL
[x] Document serialize/deserialize: KVPair linked list ↔ page.data bytes (format: n_pairs u16 + key_len/key/val_type/val_data per pair)
[x] META page (page 1): collection catalog (name + idx_page + next_id + count)
[x] Index page (PAGE_TYPE_DOC_IDX): doc_id → page_id array, persist vào 1 page
[x] In-RAM index cache: load_meta → doc_page_ids[doc_id] = page_id, save_meta → flush
[x] ddb_create / ddb_open / ddb_close
[x] ddb_create_coll / ddb_get_coll / ddb_drop_coll / ddb_list_colls
[x] ddb_insert_doc: serialize → alloc page → write (auto-assign id)
[x] ddb_read_doc: lookup page_id → pm_read_page → deserialize → Document*
[x] ddb_update_doc: serialize new doc → overwrite existing page
[x] ddb_delete_doc: zero index entry + decrement count (page orphaned — free list chưa implement)
[x] ddb_scan: iterate all non-null docs, gọi callback
[x] executor_disk.c: executor song song cho DiskDB (clone docs vào HugoResult, caller free)
[x] main_disk.c: CLI mới dùng executor_disk + DiskDB
[x] CRC tamper test: flip 1 byte trong doc page → scan skip doc (CRC fail)
[x] Test: 36/36 (DiskDB standalone) + 20/20 (E2E executor)
    - Basic insert + read back
    - Persistence close + reopen: 10 docs verify name + age
    - Update in-place
    - Delete + persistence of deletion
    - Reject doc quá lớn (> 4077 bytes)
    - Multi-collection
    - Scan (visit 18/20 docs after 2 deletes, sum verify)
    - E2E: Cross-session persistence (insert + cochin session 1 → verify session 2)
    - E2E: Delete + cross-session persistence
    - E2E: Sort + limit + skip on disk
    - E2E: CRC tamper detection (1 byte corrupt → 0 docs readable)
```

#### Phase 8.b — WAL Integration

```
[x] DiskDB thêm: Wal wal, int wal_enabled, char log_path[512]
[x] derive_log_path: "mydb.hugo" → "mydb.hugolog"
[x] ddb_create: mở WAL + xóa log cũ
[x] ddb_open: nếu WAL có entries → wal_recover → wal_truncate trước load_meta
[x] ddb_close: wal_truncate + wal_close (clean shutdown)
[x] ddb_insert_doc: WAL wrap — before=zeros, after=doc_data → BEGIN + UPDATE + COMMIT + sync → rồi mới pm_write_page
[x] ddb_update_doc: WAL wrap — before=old page data, after=new doc data
[x] WAL recovery fix: page_count extend khi WAL tham chiếu page ngoài range
[x] simulate_crash helper: close raw file handles WITHOUT wal_truncate, save_meta
[x] Test: 10/10 passed
    - WAL ghi đúng thứ tự (1 BEGIN + 1 UPDATE + 1 COMMIT)
    - Clean close → WAL truncated (size = 0)
    - Crash sau insert → reopen OK, recovery chạy
    - Crash sau meta save → Alice còn, Bob mất do meta không save (known MVP limit)
    - Page corrupt 0xFF → WAL REDO phục hồi → page đọc được (CRC valid)
```

---

### Final Phase — Web UI + Bulk Operations + Benchmark ✅

```
[x] HTTP server tối giản (http_server.c): cross-platform (BSD sockets / Winsock)
    - Blocking single-thread, localhost-only (127.0.0.1)
    - Parse request line + headers + Content-Length body
    - Route dispatch: method + path exact match (strip query string)
    - CORS headers (Access-Control-Allow-Origin: *)
    - Response: status line + Content-Type + Content-Length + body
    - Body limit: 16MB (cho bulk import)

[x] JSON API (hugo_api.c): DiskDB → JSON bridge
    - hugo_api_exec: HugoQL string → JSON response (ok/err + count + docs[])
    - hugo_api_list_collections: JSON array { name, count, next_id }
    - hugo_api_health: JSON { status, db, collections, wal_enabled }
    - JSON builder: minimal, no deps, escape " \ control chars, \uXXXX unicode

[x] HTTP endpoints (hugo_serve.c):
    - GET  /            — Web UI (embedded HTML, ~39KB)
    - GET  /health      — DB status
    - GET  /collections — list collections + counts
    - POST /query       — execute 1 HugoQL query
    - POST /import?coll=<name> — bulk import JSONL
    - POST /batch       — execute multiple queries + timing stats

[x] Bulk import (bulk_import.c):
    - JSONL parser tối giản: string (escape \" \\ \n \r \t \uXXXX → UTF-8), number, bool, null
    - Nested object/array → skip field (không lỗi, flat schema only)
    - Stream insert: đọc từng dòng, parse → Document → ddb_insert_doc
    - bulk_import_file / bulk_import_buffer
    - Stats: lines_read, docs_inserted, parse_errors, insert_errors, elapsed_sec, bytes_read

[x] Batch runner (batch_runner.c):
    - Đọc file hoặc buffer, mỗi dòng 1 HugoQL query
    - Comment: -- hoặc # đầu dòng. Blank lines bỏ qua. Trailing ; strip
    - Per-query timing (clock_gettime CLOCK_MONOTONIC trên Linux, clock() trên Windows)
    - Aggregate stats: total, ok, err, total_sec, avg/min/max/p50/p95/p99 ms
    - batch_run_file (CLI verbose output) / batch_run_buffer (HTTP JSON response)

[x] CLI flags (main_disk.c):
    - hugo_disk <db.hugo>                              — interactive REPL
    - hugo_disk <db.hugo> --import <file.jsonl> <coll>  — bulk import + stats
    - hugo_disk <db.hugo> --run <file.hugoql>           — batch query + timing report
    - hugo_disk --help

[x] Web UI — MongoDB Compass-style (ui.html, 39KB):
    - Theme: nền trắng, accent #00ED64 xanh lá, dark topbar #1C2D38
    - Font: Source Sans 3 + Source Code Pro (Google Fonts)
    - Sidebar: collection tree (icon + name + count + hover dots), active highlight xanh lá
    - Top bar: logo 🍃 HUGO DB + db badge + status dot
    - Breadcrumb: hugo › collection › tab (click navigate)
    - Tab bar: Overview | Documents | Query | Batch | Import (badge count)
    - Tab Overview: stat cards (DB name, collections, total docs, WAL on/off) + collection table
    - Tab Documents: filter bar (giống Compass query bar) + toolbar (ADD DATA, QUERY, pagination, per-page select, refresh, view toggle ☰/⊞) + document cards (list view) hoặc table (table view) + sort columns click + page navigation ◀ ▶
    - Tab Query: HugoQL editor (textarea) + Ctrl+Enter + sample buttons + view toggle ☰/⊞ cho kết quả (list view / table view, table không sort) + Find/Reset
    - Tab Batch: multi-query editor + Run Batch + timing stats panel (7 metrics) + per-query result table
    - Tab Import: collection name input + drag-drop JSONL file + browse button + paste JSONL expandable + import stats (lines, inserted, errors, elapsed, throughput)
    - Auto-refresh status mỗi 15s
    - No framework (VanillaJS), no build step, embedded vào C binary qua scripts/embed_ui.py

[x] Embed pipeline: ui.html → scripts/embed_ui.py → src/core/ui_html.h (const char UI_HTML[])

[x] WAL bug fix: MAX_TX hardcoded 4096 → dynamic grow (phát hiện khi bulk import 10k docs)

[x] Sample data:
    - samples/users.jsonl: 10 docs demo nhỏ
    - samples/megadata.jsonl: 5000 docs, 16 fields (10 luôn có, 6 sparse 10-61%), 1.2 MB
    - samples/demo.hugoql: 8 queries demo
    - samples/full_test.txt: 95 queries, 12 sections bao phủ mọi chức năng đã implement

[x] Test: 26/26 (JSON API) + 35/35 (bulk import + batch runner)
    - Health, list collections, insert + find flow, parse error JSON, JSON escape, complex query
    - Import 100 docs, parse edge cases (escape, unicode, comment, nested skip, broken line)
    - Import 10,000 docs + throughput measure + persistence verify
    - Batch runner: 9 queries file, 5 queries buffer, timing stats
    - E2E: import 1000 docs + 5 batch queries on large DB
    - E2E curl: HTTP import + batch + pagination + collections
```

---

### Tổng kết

```
Phases hoàn thành:   10 (tất cả)
Test targets:        15
Unit/integration:    425 tests
Stress test:         1,000,000 B-tree operations
Crash test:          200 automated WAL recovery iterations
Sample data:         5,000 documents (1.2 MB JSONL)
Test queries:        95 queries bao phủ mọi chức năng
Source files:        28 (.c + .h)
Lines of C:          ~8,200
Lines of HTML/JS:    ~1,100
Binaries:            3 (hugo, hugo_disk, hugo_serve)
```

---

### Chưa implement (deferred)

```
[ ] gomail aggregation: pou (COUNT), sep (SUM), awr (AVG), mie (MIN), maf (MAX)
[ ] gremb bi execution: GROUP BY trong executor
[ ] madecoidu / delecoidu: secondary indexes (B-tree trên field)
[ ] $tg / $ktg: IN / NOT IN operator execution
[ ] $vnot: NOT condition execution
[ ] $don / $loi: array push/pull execution
[ ] $rasoat: join / $lookup execution
[ ] exepanus: query plan / explain
[ ] vietinfo batch: insert array of documents cùng lúc
[ ] dotted path: address.city trong doc_get_field / doc_set_field
[ ] usf: multi-database support
[ ] ginan/cometi/tulaberk: real transaction scope (hiện tại auto-commit per operation)
[ ] Buffer Pool tích hợp DiskDB: hiện đọc/ghi trực tiếp qua PageManager
[ ] Lock Manager tích hợp executor: multi-user concurrent access
[ ] Free list page reuse: deleted doc pages không được reuse
[ ] Overflow pages: document > 4077 bytes
[ ] Background flush thread (Buffer Pool)
[ ] linenoise: CLI history + arrow keys
[ ] Benchmark vs SQLite
```

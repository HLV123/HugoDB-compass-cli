# HUGO DB

Document Database viết bằng C thuần, có query language riêng **HugoQL**, CLI terminal và Web GUI.

---

## Về dự án này

HUGO DB là dự án cá nhân, **làm một mình từ đầu đến cuối**. Không có team, không có đồng đội review code hay chia việc.

Mục tiêu ban đầu là xây một hệ thống database hoàn chỉnh — crash recovery, concurrent transactions, query optimizer, GUI. Nhưng thực tế, một người không thể hoàn thành hết mọi thứ đến mức production-ready. Mỗi phần trong database engine đều là một lĩnh vực chuyên sâu riêng mà các team chuyên nghiệp cần nhiều engineer và nhiều năm.

**Vì vậy, cách tiếp cận của dự án là: mỗi phần Stage 1 chỉ làm đủ để hiểu bản chất, rồi dừng.** Không cố hoàn thiện 100% — cái quan trọng là kiến thức thu được khi implement, không phải sản phẩm cuối cùng.

Dự án này **không phải toy DB giáo khoa** (có WAL thật, có crash test thật, có 425 automated tests), nhưng cũng **không phải production database** (chưa có aggregation, chưa có real transactions, single-thread).

---

## Kiến thức thu được

Đây là phần quan trọng nhất. Mỗi phase của dự án đều gắn với một mảng kiến thức cụ thể — không phải chỉ đọc lý thuyết mà phải implement, debug, tìm bug rồi fix.

### Phase 1 — Page Manager + CRC32

**Kiến thức:** Cách database thực sự lưu dữ liệu xuống disk.

Không phải `fwrite(&struct)` — đó là sai lầm phổ biến. Struct có padding khác nhau giữa compilers, endianness khác nhau giữa CPU. Database thật serialize từng byte thủ công, big-endian cố định, để file tạo trên Windows đọc được trên Linux.

CRC32 checksum mỗi page — không phải "nice to have" mà là yêu cầu bắt buộc. Disk có thể flip bit bất kỳ lúc nào (bad sector, power loss giữa write). Không có checksum = đọc data sai mà không biết.

*Học được: binary file format design, byte-level serialization, data integrity verification, cross-platform I/O abstraction.*

### Phase 2 — B-tree

**Kiến thức:** Data structure cốt lõi của mọi database.

B-tree không khó về concept nhưng cực kỳ khó implement đúng 100%. Preemptive split khi insert (CLRS chapter 18) — phải split node CON trước khi descend, không phải sau. Delete còn phức tạp hơn: 6 cases (leaf direct, internal borrow predecessor/successor, merge). Sai 1 case = data loss silent.

Property-based testing là cách duy nhất để tin B-tree đúng: random 1 triệu operations, sau mỗi op verify toàn bộ invariants (sorted keys, min/max keys, all leaves same depth), so sánh với hash map model. Nếu 1 lần sai trong 1 triệu = có bug.

Bug thực tế tìm được: `node_search` descend sai child khi key match tại internal node — chỉ lộ ra ở pattern insert cụ thể, 45 test cases đơn lẻ không tìm ra, phải chạy random 10K ops mới thấy.

*Học được: B-tree algorithms (CLRS ch.18- một cuốn sách nổi tiếng nhưng mình chỉ biết đến sau khi được Thầy PPM giới thiệu ), property-based testing, disk-backed data structures, page-level storage mapping.*

### Phase 3 — Buffer Pool

**Kiến thức:** Tại sao database không đọc disk mỗi lần query.

OS có page cache, nhưng database tự quản lý buffer pool vì cần kiểm soát: pin page đang dùng (không cho evict), biết page nào dirty (cần flush), quyết định evict policy (LRU, clock, 2Q). PostgreSQL, MySQL, SQLite đều có buffer pool riêng.

Pin semantics: thread A đang đọc page thì thread B không được evict page đó. Nếu tất cả frames đều pinned và cần frame mới → phải trả lỗi thay vì corrupt.

*Học được: memory management cho disk-based systems, LRU eviction, pin/unpin semantics, cache hit rate analysis.*

### Phase 4 — WAL + Crash Recovery

**Kiến thức:** Tại sao database không mất data khi mất điện.

Đây là phần khó nhất và quan trọng nhất. Rule duy nhất: **ghi log TRƯỚC khi ghi data** (Write-Ahead). Nếu crash sau ghi log nhưng trước ghi data → restart đọc log → REDO. Nếu crash trước ghi log → không có gì xảy ra, transaction coi như chưa bắt đầu.

ARIES algorithm (3 passes): Analysis → REDO → UNDO. Nghe đơn giản nhưng edge cases rất nhiều: transaction có BEGIN nhưng không COMMIT (loser) vs có BEGIN + ABORT (ứng dụng đã tự rollback) — phải phân biệt, không UNDO aborted tx. Bug thực tế: ban đầu coi aborted = loser → UNDO → ghi đè data của committed tx khác.

Automated crash test: tạo random transactions, crash tại random point, verify recovery. 200 iterations × 50 tx mỗi iteration = 10,000 crash scenarios. Đây là cách PostgreSQL, SQLite test WAL — không có cách nào khác.

*Học được: ARIES crash recovery, write-ahead logging protocol, fsync semantics, before/after image, transaction durability guarantee.*

### Phase 5 — Lock Manager + 2PL

**Kiến thức:** Concurrent access mà không corrupt data.

Two-Phase Locking: phase 1 chỉ acquire locks, phase 2 chỉ release. Vi phạm = có thể thấy inconsistent state. Shared lock cho read (nhiều reader đồng thời OK), Exclusive lock cho write (block tất cả).

Deadlock: tx A giữ lock 1, chờ lock 2; tx B giữ lock 2, chờ lock 1 → cả hai chờ nhau vô hạn. Detect bằng wait-for graph: mỗi "chờ" = 1 cạnh, có cycle = deadlock. DFS tìm cycle. Abort 1 tx để phá vòng.

*Học được: concurrency control, 2PL protocol, deadlock detection (wait-for graph), lock upgrade, fairness guarantees.*

### Phase 6 — Query Language Parser

**Kiến thức:** Cách biến string thành lệnh máy hiểu được.

Pipeline chuẩn: **Tokenizer** (string → tokens) → **Parser** (tokens → AST) → **Executor** (AST → storage calls).

Tokenizer xử lý: case-insensitive keywords (`FUNDEN` = `funden`), case-sensitive identifiers (`Users` ≠ `users`), operator prefix (`$bh`, `$bg`), string literals with quotes, number literals, JSON-like document syntax `{ key: value }`.

Parser challenge đặc biệt: **bigram keywords**. `orange bi` là 2 tokens nhưng 1 keyword (ORDER BY). Giải pháp: scan pass bình thường, rồi merge pass: nếu token[i] = "orange" và token[i+1] = "bi" → merge thành 1 token TOK_ORANGE_BI.

Condition tree: `haar age $bh 18 $vand city $bg "HN"` → binary tree `AND(CMP(age > 18), CMP(city = "HN"))`. Recursive descent parser.

*Học được: lexical analysis (tokenizer), syntax analysis (recursive descent parser), AST design, operator precedence, bigram token merging.*

### Phase 7 — Executor + CLI REPL

**Kiến thức:** Từ AST đến kết quả.

Executor = interpreter cho AST. Mỗi verb type dispatch đến handler riêng. `funden` = scan collection → evaluate condition tree trên mỗi doc → sort → skip → limit. `cochin` = scan → filter → modify matching docs in-place.

Condition evaluation recursive: `eval(AND node)` = `eval(left) && eval(right)`. `eval(CMP node)` = lấy field value từ document → so sánh với condition value.

REPL: read line → tokenize → parse → execute → print result → loop. Meta commands (`\help`, `\timing`) xử lý riêng trước khi vào parser.

*Học được: tree-walking interpreter, query execution model (scan + filter + sort), REPL architecture, result formatting.*

### Phase 8 — Disk-Backed Storage + WAL Integration

**Kiến thức:** Gắn tất cả các phần lại thành hệ thống hoạt động.

Đây là phase khó nhất về engineering (không phải algorithm). Mỗi module đã test standalone nhưng khi tích hợp: WAL ghi before/after image cho document page, recovery phải extend page_count nếu crash trước flush header, META page phải persist collection catalog đúng thời điểm.

Bug tìm được khi tích hợp: WAL recovery có `MAX_TX = 4096` hardcoded → bulk import 10K docs → 6000 tx bị coi là loser → UNDO sai. 45 test cases cho WAL standalone đều pass, chỉ bulk import mới lộ.

*Học được: systems integration, end-to-end data flow, the difference between "each module works" and "the system works", defensive programming against stale metadata.*

### Final Phase — Web UI + Bulk Operations

**Kiến thức:** Đưa database engine thành sản phẩm người dùng chạm được.

HTTP server tối giản: parse request line, extract Content-Length, route dispatch, serialize JSON response. Không dùng library — viết từ socket level (BSD sockets trên Linux, Winsock trên Windows). Hiểu được: HTTP/1.1 là text protocol, request = method + path + headers + body, response = status + headers + body.

JSONL parser: đọc từng dòng, parse JSON object (handle escape sequences `\"`, `\\`, `\uXXXX` → UTF-8 encoding), skip nested objects, stream insert — không load toàn bộ file vào RAM.

Batch query runner: timing mỗi query bằng `clock_gettime(CLOCK_MONOTONIC)`, sort timings, tính percentiles p50/p95/p99 — đây là cách production systems đo performance.

Web UI embed vào binary: convert HTML → C string constant → compile vào executable. Một file `.exe` duy nhất chứa cả database engine + HTTP server + 39KB web UI.

*Học được: HTTP protocol từ socket level, JSON parsing, streaming data processing, performance measurement (percentiles), binary embedding.*

---

## Tổng hợp kiến thức

```
Lĩnh vực                         Từ Phase
──────────────────────────────── ─────────
Binary file formats              1
Cross-platform I/O               1
Data integrity (CRC32)           1
B-tree algorithms                2
Property-based testing           2
Memory management (Buffer Pool)  3
Crash recovery (ARIES/WAL)       4
Concurrency control (2PL)        5
Deadlock detection               5
Lexical analysis (Tokenizer)     6
Syntax analysis (Parser)         6
AST design                       6
Query execution (Interpreter)    7
Systems integration              8
HTTP protocol                    Final
JSON parsing                     Final
Performance measurement          Final
```

---

## Định danh dự án

```
Tên DB:               HUGO DB
Query language:        HugoQL
File dữ liệu:         .hugo (binary, page-based, CRC32 per page)
File WAL:              .hugolog (auto-truncate khi clean close)
CLI prompt:            hugo>
Magic number:          0x48554755 (big-endian)
Version:               1
Page size:             4096 bytes
Default port:          7777 (HTTP server)
```

## Mô hình dữ liệu

```
Database (.hugo file)
  └── Collections
        └── Documents (JSON-like, schema-flexible)

Ví dụ:
  mydb.hugo
    ├── users
    │     ├── { id: 1, name: "Alice", age: 20, city: "HN" }
    │     └── { id: 2, name: "Bob", age: 22 }
    └── orders
          └── { id: 1, user_id: 1, total: 500 }
```

- Document tối đa 4070 bytes (1 page)
- Auto-assign `id` field khi insert
- Schema flexible: mỗi document có thể có fields khác nhau

## Cách chạy

```bash
# Build (Windows MinGW)
chcp 65001
mingw32-make test           # 425 tests + 1M stress + 200 crash
mingw32-make cli_disk       # CLI disk-backed
mingw32-make serve          # HTTP server + Web UI

# Import data + chạy query
./hugo_disk.exe mydb.hugo --import samples/megadata.jsonl employees
./hugo_disk.exe mydb.hugo --run samples/full_test.txt

# Web UI
./hugo_serve.exe mydb.hugo 7777
# mở browser: http://127.0.0.1:7777
```

## Thống kê

```
Source:      60 files, 12,113 lines C, 838 lines HTML/JS
Tests:       425 unit/integration + 1M stress + 200 crash iterations
Binaries:    3 (hugo, hugo_disk, hugo_serve)
Sample data: 5,000 documents (1.2 MB), 95 test queries
```

---

*Dự án phát triển bởi 1 người. Mỗi module implement đủ để hiểu bản chất, không cố hoàn thiện production-ready. Kiến thức quan trọng hơn sản phẩm.*

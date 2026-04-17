# HUGO DB

HUGO DB là một Document Database viết bằng C thuần, có query language riêng tên **HugoQL**, giao diện CLI chạy trên terminal/PowerShell và giao diện Web GUI theo phong cách MongoDB Compass.

Dự án phát triển bởi 1 người, không có team. Mục đích chính là học kiến thức hệ thống (storage engine, crash recovery, query parsing, concurrency control) thông qua việc tự tay implement từ đầu — không phải copy tutorial hay wrap library có sẵn.

---

## Trạng thái hiện tại

Backend đã chạy được **100% lệnh trong spec HugoQL** — tất cả 15 verbs, 17 operators, 5 clauses, 5 aggregation functions đều execute được trên DiskDB engine thật.

Dự án chia làm 2 giai đoạn:

**Giai đoạn 1** xây nền tảng storage engine và đưa lên được khoảng 52% keywords execute: page manager với CRC32, B-tree (RAM + disk), buffer pool, WAL crash recovery (ARIES 3-pass), lock manager 2PL, HugoQL parser, executor cho các lệnh cơ bản (funden/vietinfo/cochin/demlet/madeco/delco/skill), CLI REPL disk-backed, Web GUI, bulk import JSONL, batch query runner. Các module như aggregation, index, join, transaction scope, và một số operators vẫn chỉ dừng ở mức parse được nhưng trả về "NOT_IMPLEMENTED".

**Giai đoạn 2** khắc phục toàn bộ phần còn thiếu:

- **Aggregation** (`gomail`): 5 hàm pou (COUNT), sep (SUM), awr (AVG), mie (MIN), maf (MAX) với `gremb bi` (GROUP BY), hỗ trợ nhiều agg functions cùng lúc
- **Operators mới**: `$tg` (IN list), `$ktg` (NOT IN), `$vnot` (NOT condition), `$don` (array push), `$loi` (array pull)
- **Dotted path**: `doc_get_field("address.city")` truy cập nested field
- **Batch insert**: `vietinfo collection [{ doc1 }, { doc2 }, ...]`
- **Secondary indexes**: `madecoidu collection.field` / `delecoidu collection.field`
- **Query plan**: `exepanus funden ...` hiển thị SCAN hay INDEX SCAN
- **Join**: `$rasoat alias from target on local_field $bg target.field`
- **Transaction scope**: `ginan` / `cometi` / `tulaberk` hoạt động thật
- **Multi-database**: `usf dbname` chuyển database context

Sau giai đoạn 2, không còn lệnh nào trả về "NOT_IMPLEMENTED" hay "no-op".

---

## Về việc tối ưu tốc độ

Việc tối ưu performance để benchmark với SQLite, MongoDB hay bất kỳ database nào đang dùng trong production là chặng đường rất dài. Đó là công việc cần team chuyên sâu, nhiều năm, và liên quan đến hàng loạt kỹ thuật mà dự án này chưa chạm tới: query optimizer với cost-based planning, vectorized execution, SIMD operations, memory-mapped I/O, concurrent buffer pool với fine-grained latching, write batching, log group commit, compression, bloom filters, partition pruning, và nhiều hơn nữa.

HUGO DB không có ý định đi theo hướng đó. Mục tiêu là **chạy được và chạy đúng** — không phải chạy nhanh. Mỗi write operation hiện tại fsync WAL riêng lẻ (đúng theo ARIES protocol nhưng rất chậm), full collection scan cho mọi query (index metadata lưu nhưng chưa dùng cho query acceleration), single-thread blocking I/O. Đây đều là những trade-off có chủ đích: ưu tiên correctness và simplicity để học, không phải performance.

---

## Kiến thức thu được

Mỗi phase của dự án gắn với một mảng kiến thức cụ thể — không phải chỉ đọc lý thuyết mà phải tự implement, tự debug, tự tìm bug rồi fix.

### Storage & I/O
- **Binary file format**: thiết kế page layout 4096 bytes, magic number, version, không bao giờ `fwrite(&struct)` vì struct padding khác nhau giữa compilers
- **Cross-platform I/O**: abstraction layer cho Linux (pread/pwrite/fsync) và Windows (ReadFile/WriteFile OVERLAPPED + FlushFileBuffers)
- **Big-endian serialization**: serialize từng byte thủ công, file tạo trên Windows đọc được trên Linux
- **CRC32 checksum**: mỗi page có checksum, phát hiện bit flip / corruption ngay khi đọc

### Data Structures
- **B-tree** (CLRS chapter 18): preemptive split/merge, 6 delete cases, property-based testing 1 triệu operations
- **Buffer Pool**: LRU eviction, pin/unpin semantics, dirty page tracking
- **Wait-for graph**: deadlock detection bằng DFS tìm cycle

### Crash Recovery
- **Write-Ahead Logging**: ghi log TRƯỚC data, fsync log TRƯỚC ghi page — rule duy nhất nhưng sai 1 chỗ là mất data
- **ARIES algorithm**: Analysis → REDO → UNDO, phân biệt committed / aborted / loser transactions
- **Automated crash testing**: 200 iterations random crash, verify recovery correctness

### Concurrency
- **Two-Phase Locking**: growing phase (acquire only) → shrinking phase (release only)
- **Lock upgrade**: S → X, block khi có reader khác
- **FIFO fairness**: tránh starvation, waiter X trước block waiter S sau

### Query Processing
- **Lexical analysis**: tokenizer với case-insensitive keywords, bigram merge (`orange bi` → 1 token)
- **Recursive descent parser**: token stream → AST tree
- **Tree-walking interpreter**: evaluate condition tree, dispatch verb handlers
- **Aggregation**: GROUP BY với hash-based grouping, multiple aggregate functions

### Systems
- **HTTP server từ socket**: parse request line, Content-Length, route dispatch, CORS — không dùng library
- **JSON parser tự viết**: handle escape sequences, unicode \uXXXX → UTF-8, streaming line-by-line
- **Binary embedding**: convert HTML → C string constant → compile vào executable

---

## Cách chạy

```bash
# Build (Windows MinGW)
chcp 65001
mingw32-make test           # chạy tất cả tests
mingw32-make cli_disk       # build CLI disk-backed
mingw32-make serve          # build HTTP server + Web UI

# Import data + chạy query batch
./hugo_disk.exe mydb.hugo --import samples/megadata.jsonl employees
./hugo_disk.exe mydb.hugo --run samples/full_test.txt

# Web UI
./hugo_serve.exe mydb.hugo 7777
# mở browser: http://127.0.0.1:7777

# REPL interactive
./hugo_disk.exe mydb.hugo
hugo> funden employees haar age $bh 25 orange bi salary desc lime 10
hugo> gomail employees gremb bi department pou score, sep salary
hugo> \q
```

---

## Cấu trúc dự án

```
hugo-db/
├── src/
│   ├── core/           ← Storage engine (page manager, B-tree, WAL, buffer pool,
│   │                      lock manager, disk DB, HTTP server, JSON API, bulk import)
│   ├── query/          ← HugoQL (tokenizer, parser, AST, executor)
│   └── cli/            ← 3 binaries (hugo, hugo_disk, hugo_serve)
├── tests/              ← 16 test suites
├── samples/            ← 5000-doc test data + 144-query test suite
├── scripts/            ← UI embed tool
├── ui.html             ← Web UI source (MongoDB Compass-style)
└── Makefile            ← Cross-platform build (Windows + Linux)
```

## Thống kê

```
Source files:          65
Lines of C:            ~13,000
Lines of HTML/JS/CSS:  ~860
Test suites:           16
Total tests:           425+ unit/integration
Stress tests:          1,000,000 B-tree operations
Crash tests:           200 automated WAL recovery iterations
Sample data:           5,000 documents (1.2 MB)
Test queries:          144 queries bao phủ 100% HugoQL
Binaries:              3 (hugo, hugo_disk, hugo_serve)
```

## Định danh

```
Tên DB:               HUGO DB
Query language:        HugoQL
File dữ liệu:         .hugo
File WAL:              .hugolog
CLI prompt:            hugo>
Magic number:          0x48554755
Page size:             4096 bytes
Default port:          7777
```

---

*Dự án phát triển bởi 1 người. Không có ý định cạnh tranh với bất kỳ database nào. Cái quan trọng là kiến thức thu được khi tự tay xây từ byte đầu tiên, không phải sản phẩm cuối cùng.*

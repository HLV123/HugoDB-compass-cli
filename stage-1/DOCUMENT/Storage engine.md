## Storage Engine

### Tổng quan kiến trúc

```
┌──────────────────────────────────────────────────────┐
│                    HugoQL Query                      │
│            "funden users haar age $bh 18"            │
└──────────────────┬───────────────────────────────────┘
                   ▼
┌──────────────────────────────────────────────────────┐
│  Tokenizer → Parser → AST → Executor                 │
│  (tokenizer.c)  (parser.c)   (executor_disk.c)       │
└──────────────────┬───────────────────────────────────┘
                   ▼
┌──────────────────────────────────────────────────────┐
│  DiskDB (disk_db.c)                                  │
│  Collection catalog, doc_id → page_id index,         │
│  serialize/deserialize Document ↔ page bytes         │
└──────────┬───────────────────────┬───────────────────┘
           ▼                       ▼
┌─────────────────────┐  ┌─────────────────────────────┐
│  WAL (wal.c)        │  │  PageManager (page.c)       │
│  .hugolog file      │  │  .hugo file                 │
│  BEGIN/UPDATE/COMMIT│  │  read_page / write_page     │
│  fsync trước data   │  │  CRC32 mỗi page             │
└─────────────────────┘  └──────────┬──────────────────┘
                                    ▼
                         ┌─────────────────────────────┐
                         │  File I/O Layer (hugo_io.h) │
                         │  hugo_io_posix.c (Linux)    │
                         │  hugo_io_win.c   (Windows)  │
                         └─────────────────────────────┘
```

Các module bổ trợ (built + tested nhưng chưa tích hợp vào DiskDB):

```
┌───────────────────┐  ┌───────────────────────────────┐
│  Buffer Pool      │  │  Lock Manager (2PL)           │
│  (buffer_pool.c)  │  │  (lock_manager.c)             │
│  LRU eviction     │  │  S/X locks, deadlock detect   │
│  pin/unpin/dirty  │  │  Wait-for graph DFS           │
└───────────────────┘  └───────────────────────────────┘

┌───────────────────┐  ┌───────────────────────────────┐
│  RAM B-tree       │  │  Disk B-tree                  │
│  (btree.c)        │  │  (dbtree.c)                   │
│  CLRS chapter 18  │  │  1 node = 1 page, persistent  │
└───────────────────┘  └───────────────────────────────┘
```

> **Trạng thái tích hợp**: DiskDB hiện đọc/ghi page trực tiếp qua
> PageManager (không qua Buffer Pool). B-tree dùng cho primary index
> được test standalone nhưng DiskDB dùng array index đơn giản hơn
> (doc_id → page_id mapping trong META page). Lock Manager test
> standalone, chưa wrap vào executor (single-user MVP).

---

### File format

#### DB Header (page 0 — đầu file `.hugo`)

```
Offset  Size  Field           Mô tả
─────── ───── ─────────────── ──────────────────────────────────
0       4     magic           0x48554755 big-endian ("HUGU" literal)
4       2     version         uint16 BE = 1
6       2     page_size       uint16 BE = 4096
8       8     page_count      uint64 BE (số page hiện có, incl. header)
16      8     root_page       uint64 BE (root B-tree page, cho dbtree)
24      8     free_list       uint64 BE (head of free page chain, chưa dùng)
32      4     checksum        uint32 BE CRC32 (với 4 byte này = 0 khi tính)
36      32    reserved        zeros
68..4095      padding         zeros

Tổng: 4096 bytes (= 1 page)
```

Verify logic khi mở file:
1. Đọc 4096 bytes đầu
2. Check magic == `0x48554755` → nếu sai: `PG_ERR_MAGIC`
3. Tính CRC32 toàn bộ 4096 bytes (với bytes 32..35 tạm = 0) → so với checksum stored → nếu sai: `PG_ERR_CHECKSUM`
4. Check version == 1 → nếu sai: `PG_ERR_VERSION`

#### Page format (mỗi page 4096 bytes)

```
Offset  Size  Field           Mô tả
─────── ───── ─────────────── ──────────────────────────────────
0       4     page_id         uint32 BE
4       1     page_type       uint8 (xem bảng dưới)
5       2     num_keys        uint16 BE (cho B-tree nodes)
7       1     dirty           uint8 (in-memory flag, bỏ qua khi đọc)
8       4     checksum        uint32 BE CRC32 (với 4 byte này = 0 khi tính)
12      7     reserved        zeros
────────────────────────────────────────────────────────────────
19      4077  data            dùng tuỳ page_type

Tổng header = 19 bytes. Data area = 4077 bytes.
```

Page types:

```
Giá trị  Tên              Mục đích
──────── ──────────────── ────────────────────────────────────
0x01     PAGE_TYPE_INTERNAL   B-tree internal node
0x02     PAGE_TYPE_LEAF       B-tree leaf node
0x03     PAGE_TYPE_OVERFLOW   Overflow data (reserved)
0x04     PAGE_TYPE_FREE       Free page (chưa implement reuse)
0x05     PAGE_TYPE_META       Collection catalog (page 1)
0x06     PAGE_TYPE_DOC        Document data (1 doc / page)
0x07     PAGE_TYPE_DOC_IDX    Document index (doc_id → page_id)
```

#### META page (page 1) — Collection catalog

```
Offset  Field
─────── ──────────────────────────────────────────
0..1    n_collections      uint16 BE

Cho mỗi collection (lặp n_collections lần):
  name_len               uint16 BE
  name                   bytes (UTF-8)
  idx_page               uint64 BE (page_id chứa index)
  next_id                uint64 BE (id tiếp theo sẽ assign)
  count                  uint64 BE (số doc hiện có)
```

#### Document data page (PAGE_TYPE_DOC, `0x06`)

Mỗi page chứa **1 document** (tối đa 4070 bytes sau serialize). Format trong `data[]`:

```
Offset  Field
─────── ──────────────────────────────────────────
0..1    n_pairs            uint16 BE

Cho mỗi KV pair (lặp n_pairs lần):
  key_len                uint16 BE
  key                    bytes (UTF-8)
  val_type               uint8:
                           0 = null
                           1 = number (f64 IEEE754 big-endian, 8 bytes)
                           2 = string (uint16 len + bytes)
                           3 = bool   (uint8: 0 hoặc 1)
  val_data               tuỳ type (xem trên)
```

Giới hạn: document serialize phải ≤ 4077 bytes. Nếu lớn hơn → `ddb_insert_doc` trả lỗi `DOC_TOO_LARGE`.

#### Document index page (PAGE_TYPE_DOC_IDX, `0x07`)

```
Offset  Field
─────── ──────────────────────────────────────────
0..3    n_entries          uint32 BE

Cho mỗi entry (lặp n_entries lần):
  doc_id                 uint64 BE
  page_id                uint64 BE
```

Mỗi collection có 1 index page. Khi mở DB, load toàn bộ index vào RAM array `doc_page_ids[doc_id] = page_id` cho O(1) lookup.

#### File layout tổng thể

```
┌──────────────────────── File .hugo ────────────────────────┐
│ Page 0:  DB Header (magic, version, page_count, ...)       │
│ Page 1:  META (collection catalog)                         │
│ Page 2:  Index page collection "users" (doc_id → page_id)  │
│ Page 3:  Index page collection "orders"                    │
│ Page 4:  Doc page (users doc id=1)                         │
│ Page 5:  Doc page (users doc id=2)                         │
│ ...                                                        │
│ Page N:  Doc page (orders doc id=1)                        │
│ ...                                                        │
└────────────────────────────────────────────────────────────┘
```

---

### B-Tree

Hai phiên bản:

#### RAM B-tree (`btree.c`)

```
Thuật toán:   CLRS chapter 18, preemptive split/merge
Min degree:   t = BTREE_T = 4 (configurable)
Max keys:     2t - 1 = 7 per node
Min keys:     t - 1  = 3 per node (trừ root)
Key type:     uint64_t
Value type:   uint64_t

Insert:  preemptive split khi descend — không bao giờ backtrack
Delete:  preemptive merge/rotate khi descend — single-pass
Search:  binary search trong node, O(log_t N)
```

Operations: `btree_insert`, `btree_delete`, `btree_search`, `btree_count`.

Invariant checker `btree_check_invariants`:
- Root: 0 ≤ num_keys ≤ 2t-1
- Internal node: t-1 ≤ num_keys ≤ 2t-1
- Leaf: t-1 ≤ num_keys ≤ 2t-1
- Keys sorted ascending
- Tất cả lá cùng depth

Tested: 45 tests + 1M ops stress test.

#### Disk B-tree (`dbtree.c`)

```
Mỗi node = 1 page (4096 bytes) trong file .hugo.
Con trỏ giữa nodes = page_id (uint64), không phải RAM pointer.
Root page_id lưu trong HugoHeader.root_page.
Cây rỗng: root_page = 0.

Node layout trong page.data (4077 bytes):
  [0]       is_leaf      u8
  [1..2]    num_keys     u16 BE
  [3..4]    pad
  [5..]     keys[]       u64 BE × num_keys
  [..]      values[]     u64 BE × num_keys
  [..]      children[]   u64 BE × (num_keys + 1)  (chỉ nếu !leaf)
```

Đọc/ghi trực tiếp qua PageManager (chưa qua Buffer Pool).

Tested: 31 tests, bao gồm property-based so sánh disk tree vs RAM tree trên 5000 operations.

---

### Buffer Pool

```
Mục đích:  Cache pages trong RAM, tránh đọc disk mỗi lần.
Eviction:  LRU (Least Recently Used) trên unpinned frames.
Capacity:  Tuỳ config (test: 8 frames; production: 1000+).

Lifecycle 1 page:
  1. bp_get(bp, page_id, &frame)  — cache hit → return; miss → evict LRU + read disk
  2. Sửa frame->page.data[...]
  3. bp_put(bp, frame, dirty=1)   — unpin, mark dirty
  4. (eviction/flush_all)         — dirty frame → write page xuống disk trước khi xoá

Pin semantics:
  - Frame đang pinned (pin_count > 0) → KHÔNG bị evict
  - Tất cả frames pinned + cần frame mới → BP_ERR_FULL
  - bp_put giảm pin_count, thêm frame vào LRU list nếu pin_count == 0

Flush:
  - bp_flush_all: ghi tất cả dirty frames xuống disk, fsync
  - Khi evict dirty frame: tự động flush frame đó trước

Stats tracked: hits, misses, evictions, flushes.
```

Tested: 15 tests bao gồm stress 10k get/put trên 100 page với BP capacity = 8.

Trạng thái: **Built + tested standalone**. Chưa tích hợp vào DiskDB (đọc/ghi trực tiếp qua PageManager).

---

### WAL (Write-Ahead Log)

**Đây là phần quan trọng nhất — nếu WAL đúng, DB không mất data.**

#### Log record format

```
File: .hugolog (cùng thư mục với .hugo)
      Tên tự derive: "mydb.hugo" → "mydb.hugolog"

Mỗi record:
Offset  Size  Field
─────── ───── ────────────────────────────────────────
0       8     lsn             uint64 BE (Log Sequence Number)
8       8     tx_id           uint64 BE (Transaction ID)
16      1     type            uint8:
                                1 = BEGIN
                                2 = COMMIT
                                3 = ABORT
                                4 = UPDATE
                                5 = CHECKPOINT
17      8     page_id         uint64 BE
25      2     offset          uint16 BE (offset trong page.data)
27      2     length          uint16 BE (bytes của mỗi image)
29      N     before_image    (length bytes — dữ liệu CŨ)
29+N    N     after_image     (length bytes — dữ liệu MỚI)
29+2N   4     checksum        uint32 BE CRC32 (toàn record, checksum field = 0 khi tính)

Total record size = 33 + 2 × length bytes
```

Record types:

```
BEGIN(tx_id):    Bắt đầu transaction. Không có data.
                 page_id = offset = length = 0.

UPDATE(tx_id):   Ghi thay đổi cho 1 page.
                 before_image = nội dung page TRƯỚC khi sửa.
                 after_image  = nội dung page SAU khi sửa.
                 length = HUGO_PAGE_DATA_SIZE (4077 bytes) cho full-page WAL.

COMMIT(tx_id):   Transaction hoàn tất thành công.
                 page_id = offset = length = 0.

ABORT(tx_id):    Transaction bị huỷ bởi ứng dụng.
                 page_id = offset = length = 0.

CHECKPOINT:      (Reserved, chưa implement)
```

#### Thứ tự write bắt buộc (KHÔNG được đảo)

```
1. Ghi WAL record (BEGIN + UPDATE + COMMIT) vào .hugolog
2. fsync() log file            ← đảm bảo log trên disk
3. MỚI ĐƯỢC ghi data page xuống .hugo

Nếu crash sau bước 2 nhưng trước bước 3:
  → WAL có COMMIT record → recovery REDO sẽ apply after_image
  → Data page chưa ghi → REDO ghi lại → KHÔNG MẤT DATA

Nếu crash sau bước 1 nhưng trước bước 2:
  → WAL có thể bị truncated → recovery detect qua checksum
  → Transaction coi như chưa commit → loser → UNDO

Nếu crash trước bước 1:
  → Không có gì trong WAL → không có gì xảy ra
```

Trong code (disk_db.c `ddb_insert_doc`):

```c
// 1. Compute page content
uint8_t after[HUGO_PAGE_DATA_SIZE];
serialize_doc(doc, after, sizeof(after));

// 2. WAL: log before writing page
uint64_t tx = wal_new_tx_id(&db->wal);
wal_log_begin(&db->wal, tx);
wal_log_update(&db->wal, tx, pid, 0, before, after, HUGO_PAGE_DATA_SIZE);
wal_log_commit(&db->wal, tx);
wal_sync(&db->wal);          // ← fsync log

// 3. AFTER sync: write page
pm_write_page(&db->pm, &page);
```

#### Crash recovery (ARIES algorithm)

3 passes khi restart:

```
Pass 1 — Analysis (scan toàn bộ log):
  Phân loại transactions:
    - committed: có cả BEGIN + COMMIT
    - aborted:   có cả BEGIN + ABORT
    - loser:     có BEGIN nhưng KHÔNG CÓ COMMIT và KHÔNG CÓ ABORT
                 (= crash giữa chừng)

Pass 2 — REDO (scan lại log):
  Cho mỗi UPDATE record thuộc committed tx:
    Đọc page từ disk, ghi after_image lên data area
    → Đảm bảo tất cả committed changes đều trên disk
  Nếu page_id > hdr.page_count: tự extend (fix crash trước flush header)

Pass 3 — UNDO (scan ngược log):
  Cho mỗi UPDATE record thuộc loser tx:
    Đọc page từ disk, ghi before_image lên data area
    → Rollback incomplete transactions
  Aborted tx KHÔNG undo (ứng dụng đã tự rollback trước ABORT)

Sau recovery: flush header + fsync → truncate WAL → log sạch
```

Flow khi `ddb_open`:

```
ddb_open("mydb.hugo")
  ├── pm_open("mydb.hugo")        — mở file, đọc header
  ├── wal_open("mydb.hugolog")    — mở WAL
  ├── if (wal.size > 0):
  │     ├── wal_recover(&wal, &pm) — REDO + UNDO
  │     └── wal_truncate(&wal)     — clear log sau recovery OK
  └── load_meta()                  — đọc collection catalog
```

Flow khi `ddb_close` (clean shutdown):

```
ddb_close()
  ├── save_meta()                  — persist collection catalog + index
  ├── wal_truncate()               — clear log (mọi thứ đã trên disk)
  ├── wal_close()
  └── pm_close()                   — flush header + close file
```

#### Test crash recovery

Tested 3 cấp:

```
Cấp 1 — Unit tests (20 tests):
  Append + iterate records
  Reopen → next_lsn/next_tx_id tiếp tục
  REDO: WAL có commit nhưng page chưa ghi → recovery ghi lại
  UNDO: WAL có begin nhưng không commit → recovery rollback
  Mixed: tx1 commit + tx2 uncommitted → REDO tx1, UNDO tx2
  Truncated tail: crash giữa write record → detect + skip

Cấp 2 — Automated crash simulation (200 iterations):
  Mỗi iteration: random 50 transactions (mix commit/abort/crash-point)
  Simulate crash tại random offset
  Recovery → verify REDO đúng cho committed, UNDO cho losers

Cấp 3 — Integration (10 tests, Phase 8.b):
  WAL enabled trong DiskDB
  Clean close → WAL truncated
  Simulate crash (close raw file handles without cleanup)
  Corrupt page data → WAL REDO phục hồi
  Crash trước meta save → data page + WAL còn
```

Bug đáng chú ý đã fix:
- **MAX_TX hardcoded 4096**: Bulk import 10k docs tạo 10k transactions → recovery chỉ track 4096 committed → 5904 bị coi loser → UNDO sai. Fix: dynamic array growth.
- **page_count stale sau crash**: Crash trước `pm_flush_header` → `page_count` trên disk nhỏ hơn thực tế → recovery skip REDO vì `page_id >= page_count`. Fix: khi WAL tham chiếu page ngoài range → extend `page_count`.
- **Aborted tx UNDO sai**: Ban đầu recovery coi aborted tx là loser → UNDO → ghi đè committed data. Fix: 3 loại riêng biệt (committed / aborted / loser), chỉ UNDO loser.

---

### Transaction Manager

Dùng **2PL (Two-Phase Locking)** — dễ implement đúng hơn MVCC:

```
Lock modes:
  S (Shared):     nhiều reader cùng lúc
  X (Exclusive):  chỉ 1 writer, block tất cả reader/writer khác

Conflict matrix:
              Đang giữ S    Đang giữ X
  Xin S       ✅ OK          ❌ WAIT
  Xin X       ❌ WAIT        ❌ WAIT

Phase rule (2PL):
  Growing phase:    acquire locks, KHÔNG release
  Shrinking phase:  release locks, KHÔNG acquire mới
  → Vi phạm: acquire sau khi đã release → LM_PHASE_VIOLATION

Lock upgrade:
  Tx giữ S, xin X trên cùng resource:
  - Không tx khác giữ S → upgrade ngay
  - Có tx khác giữ S → WAIT

Deadlock detection: Wait-for graph
  - Khi tx A wait tx B → cạnh A → B trong graph
  - Mỗi lần acquire wait → DFS tìm cycle
  - Có cycle → return LM_DEADLOCK → caller abort tx
```

FIFO fairness: waiter X đứng trước trong queue sẽ block waiter S đến sau, tránh starvation.

Tested: 30 tests bao gồm conflict matrix, multi-reader, lock upgrade, deadlock 2-way + 3-way cycle, FIFO fairness, 2PL phase violation, stress 1000 ops.

Trạng thái: **Built + tested standalone**. Trong DiskDB, mỗi operation là auto-commit single transaction (single-user MVP). Lock Manager sẽ tích hợp khi thêm multi-user concurrent access.

---

## File I/O Layer — Windows Specific

### Abstraction layer

```c
// hugo_io.h — cùng API cho mọi platform
HugoFile* hugo_open (const char *path, int flags);
int       hugo_read (HugoFile *f, void *buf, size_t size, uint64_t offset);
int       hugo_write(HugoFile *f, const void *buf, size_t size, uint64_t offset);
int       hugo_sync (HugoFile *f);
int64_t   hugo_size (HugoFile *f);
void      hugo_close(HugoFile *f);
```

Flags: `HUGO_OPEN_RDONLY`, `HUGO_OPEN_RDWR`, `HUGO_OPEN_CREATE`.

Hai implementation file: `hugo_io_posix.c` (Linux/macOS), `hugo_io_win.c` (Windows).
Makefile tự chọn theo `$(OS)`.

### Sự khác nhau quan trọng

```
Chức năng             Linux                    Windows
──────────────────── ──────────────────────── ────────────────────────
Mở file              open()                   CreateFileA()
Đọc tại offset       pread()                  ReadFile + OVERLAPPED
Ghi tại offset       pwrite()                 WriteFile + OVERLAPPED
Flush xuống disk     fsync()                  FlushFileBuffers()
Lấy file size        fstat() → st_size        GetFileSizeEx()
Đóng file            close()                  CloseHandle()
```

Lý do phải abstract từ ngày đầu:
- `pread/pwrite` trên Linux là atomic (đọc/ghi tại offset không thay đổi file position) — Windows không có tương đương trực tiếp, phải dùng OVERLAPPED struct.
- `fsync` trên Linux flush cả data lẫn metadata — Windows `FlushFileBuffers` tương đương nhưng API khác.
- Path separator `/` vs `\` — code chỉ dùng `/` hoặc relative path, Windows handle được cả hai.

---

## Serialization — Byte-Level

### Nguyên tắc

```
KHÔNG BAO GIỜ fwrite(&struct, sizeof(struct), 1, f).

Lý do:
  - struct padding khác nhau giữa compilers (MSVC vs GCC vs Clang)
  - Endianness khác nhau giữa architectures (x86 = little, ARM = big/little)
  - Không reproducible binary file

Thay vào đó: serialize TỪNG FIELD thủ công:
  write_u16_be(buf + offset, value);
  write_u32_be(buf + offset, value);
  write_u64_be(buf + offset, value);
```

### Endianness

```
Chốt cứng: Big-endian (network byte order) cho MỌI integer trên disk.

Inline functions (serializer.h):

  write_u16_be(p, v):  p[0] = v >> 8;   p[1] = v;
  write_u32_be(p, v):  p[0] = v >> 24;  p[1] = v >> 16;  p[2] = v >> 8;  p[3] = v;
  write_u64_be(p, v):  8 bytes, MSB first

  read_u16_be(p):      return (p[0] << 8) | p[1];
  read_u32_be(p):      return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
  read_u64_be(p):      8 bytes decode

Floating-point: reinterpret f64 as u64 → write_u64_be.
  union { double d; uint64_t u; } conv;
  conv.d = value;
  write_u64_be(p, conv.u);
```

### Checksum

```
Algorithm:  CRC32 (IEEE 802.3, polynomial 0xEDB88320)
Usage:      Mỗi page + mỗi WAL record + DB header
Location:   checksum field tại offset cố định trong mỗi structure

Tính checksum:
  1. Đặt checksum field = 0x00000000
  2. Tính CRC32 toàn bộ buffer (4096 bytes cho page, variable cho WAL record)
  3. Ghi kết quả vào checksum field
  4. Ghi buffer xuống disk

Verify checksum:
  1. Đọc buffer từ disk
  2. Lưu checksum field
  3. Đặt checksum field = 0x00000000
  4. Tính CRC32 toàn bộ buffer
  5. So sánh với stored checksum
  6. Nếu khác → PG_ERR_CHECKSUM

Tested: Known vectors (empty, "a", "123456789"), deterministic, 1-bit flip detection,
        10,000 page write/read/verify, data page tampering → scan skip.
```

---

## HugoQL Parser

### Pipeline

```
Input string
    │
    ▼
┌──────────────────────────────────────────────────────────┐
│ Tokenizer (tokenizer.c)                                  │
│                                                          │
│ "funden users haar age $bh 18"                           │
│     ↓                                                    │
│ [VERB_FUNDEN] [IDENT "users"] [HAAR] [IDENT "age"]       │
│ [OP_BH] [NUM 18] [EOF]                                   │
│                                                          │
│ Case-insensitive: "FUNDEN" → VERB_FUNDEN                 │
│ Bigram merge: "orange" + "bi" → TOK_ORANGE_BI            │
│ Operator prefix: "$bh" → TOK_OP_BH                       │
└──────────────────────┬───────────────────────────────────┘
                       ▼
┌──────────────────────────────────────────────────────────┐
│ Parser (parser.c)                                        │
│                                                          │
│ Token stream → AST (Query struct)                        │
│                                                          │
│ Query {                                                  │
│   verb: VERB_FUNDEN                                      │
│   collection: "users"                                    │
│   haar: Condition { field:"age", op:BH, value:18 }       │
│   orange_bi: NULL                                        │
│   lime: -1 (unlimited)                                   │
│   skopan: 0                                              │
│ }                                                        │
└──────────────────────┬───────────────────────────────────┘
                       ▼
┌──────────────────────────────────────────────────────────┐
│ Executor (executor_disk.c)                               │
│                                                          │
│ AST → DiskDB API calls → HugoResult                      │
│ funden: scan collection → filter → sort → skip → limit   │
│ vietinfo: serialize doc → alloc page → write             │
│ cochin: scan + filter → read doc → modify → write back   │
│ demlet: scan + filter → delete matching docs             │
└──────────────────────────────────────────────────────────┘
```

### AST structure

```c
Query {
    QueryVerb  verb;           // VERB_FUNDEN, VERB_VIETINFO, ...
    char       collection[64]; // target collection name
    Condition *haar;           // filter tree (AND/OR/CMP/EXISTS)
    SetOp     *set_ops;        // linked list: $quy/$don/$loi
    Document  *payload;        // document literal cho vietinfo
    SortField *orange_bi;      // linked list sort fields
    int        lime;           // limit (-1 = unlimited)
    int        skopan;         // skip/offset (0 = none)
    GroupSpec  *gremb_bi;      // group by spec (parse OK, chưa execute)
    char       error[256];     // parse error message
}
```

Condition tree:

```
Condition {
    type:   COND_CMP | COND_AND | COND_OR | COND_NOT | COND_EXISTS
    field:  "age"
    op:     TOK_OP_BH ($bh, greater than)
    value:  { type: VAL_NUM, num: 18.0 }
    left:   (for AND/OR: left subtree)
    right:  (for AND/OR: right subtree)
}

Ví dụ: "haar age $bh 18 $vand city $bg \"HN\""
→ Condition {
    type: COND_AND,
    left:  { type: COND_CMP, field: "age", op: BH, value: 18 },
    right: { type: COND_CMP, field: "city", op: BG, value: "HN" }
  }
```

### Xử lý bigram keyword

`orange bi` và `gremb bi` là hai token nhưng là một keyword:

```
Tokenizer scan pass:
  "funden users orange bi age desc"
  → [FUNDEN] [IDENT "users"] [IDENT "orange"] [IDENT "bi"] [IDENT "age"] [DESC]

Bigram merge pass (sau scan):
  Quét token[i] + token[i+1]:
    "orange" + "bi" → merge thành TOK_ORANGE_BI, xoá token i+1
    "gremb"  + "bi" → merge thành TOK_GREMB_BI

Kết quả:
  → [FUNDEN] [IDENT "users"] [ORANGE_BI] [IDENT "age"] [DESC]
```

Tested: 89 parser tests, bao gồm tất cả 15 verbs, bigram handling, compound conditions, sort multi-field, document literals, error cases.

---

## CLI — REPL

3 binaries:

#### `hugo` — RAM-only MVP

```
In-memory collections (HugoDatabase). Persist qua db_save/db_load (custom binary format).
Dùng cho quick testing, không có WAL/crash recovery.

Prompt: hugo>
Meta commands: \help, \q, \timing, \open <path>, \save, \close
```

#### `hugo_disk` — Disk-backed

```
DiskDB engine. Mỗi operation persist xuống page file + WAL.

Prompt: hugo>
Meta commands: \help, \q, \timing, \close
CLI flags:
  hugo_disk <db.hugo>                              — interactive REPL
  hugo_disk <db.hugo> --import <file.jsonl> <coll>  — bulk import
  hugo_disk <db.hugo> --run <file.hugoql>           — batch query + timing
  hugo_disk --help                                  — usage

Batch output:
  [   0.16 ms] funden users                    → ok 100 docs
  [   0.08 ms] funden users haar age $bh 26    → ok 42 docs
  ─────────────────────────────────────────────
  3 queries · 3 ok · avg=0.079ms · p50=0.076ms · p95=0.157ms
```

#### `hugo_serve` — HTTP server + Web UI

```
DiskDB + embedded HTTP server + MongoDB Compass-style Web UI.

Usage: hugo_serve <db.hugo> [port]
Default port: 7777
UI: http://127.0.0.1:7777
```

---

## GUI

### Stack

```
Backend:   C (DiskDB engine + minimal HTTP/1.1 server)
Frontend:  Single HTML file (38KB), embedded vào binary
           VanillaJS, no framework, no build step
           CSS custom properties for theming
Font:      Source Sans 3 + Source Code Pro (Google Fonts CDN)

Server:    Blocking single-thread, BSD sockets (POSIX) / Winsock (Windows)
           Localhost-only binding (127.0.0.1)
           CORS enabled for development
```

### HTTP endpoints

```
GET  /               Web UI (embedded HTML)
GET  /health         {"status":"ok","db":"mydb","collections":2,"wal_enabled":true}
GET  /collections    {"ok":true,"collections":[{"name":"users","count":100,"next_id":101}]}
POST /query          Body: HugoQL → {"ok":true,"count":3,"docs":[...]}
POST /import?coll=X  Body: JSONL  → {"ok":true,"docs_inserted":5000,"elapsed_sec":1.45}
POST /batch          Body: multi-query → {"ok":true,"total":5,"p50_ms":0.14,...,"results":[...]}
```

### Tính năng GUI

```
Tab Overview:     Stats DB (collections, total docs, WAL), bảng collections
Tab Documents:    Browse docs, pagination (◀ ▶), per-page (25/50/100/200),
                  list view (document cards) / table view toggle,
                  sort columns (click header), filter bar
Tab Query:        HugoQL editor, Ctrl+Enter, list/table result toggle,
                  sample query buttons
Tab Batch:        Multi-query editor, timing stats (p50/p95/p99),
                  per-query result table
Tab Import:       Drag-drop JSONL file, paste JSONL, collection auto-create,
                  import stats (throughput, error count)

Sidebar:          Collection tree (giống MongoDB Compass),
                  click → chuyển tab Documents,
                  active highlight, document count badge
Breadcrumb:       hugo › users › Query (click navigate)
Status bar:       Connection status dot, WAL on/off, collection count
```

### Tại sao VanillaJS, không React

```
1. Zero build step: không cần Node, npm, webpack — 1 file HTML embed vào C binary
2. Binary size: 38KB HTML vs 500KB+ React bundle
3. No runtime dependency: chạy offline, không cần CDN (trừ fonts, graceful fallback)
4. Đơn giản để maintain: 1 file, grep được, không cần source map
5. Performance: DOM manipulation trực tiếp, không virtual DOM overhead
6. Target audience: developers xem source code — dễ hiểu hơn React
7. Phù hợp scope: UI đơn giản (5 tabs, CRUD), không cần component system
```

---

## Thống kê codebase

```
Source files:         28 files (.c + .h)
Test files:           15 test files
Lines of C code:      ~8,200 LOC
Lines of HTML/JS/CSS: ~1,100 LOC (ui.html)
Total tests:          425 unit/integration tests
Stress tests:         1,000,000 B-tree operations
Crash tests:          200 automated WAL recovery iterations
Sample data:          5,000 docs JSONL (1.2 MB)
```

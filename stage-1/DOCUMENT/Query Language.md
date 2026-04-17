## HugoQL — Query Language

### Nguyên tắc thiết kế

```
- Tất cả từ khoá viết thường
- Prefix $ cho operators
- Cấu trúc câu: VERB target [CONDITION] [MODIFIER]
- Mọi câu lệnh theo cùng 1 pattern — không có ngoại lệ
- Case-insensitive (parser accept cả hoa lẫn thường)
```

---

### Bảng từ khoá chính thức

#### Động từ chính (Verbs)

| Verb           | Mô tả                      | Trạng thái  |
| -------------- | --------------------------- | ----------- |
| `funden`       | Đọc / truy vấn documents   | ✅ Hoàn tất  |
| `vietinfo`     | Ghi document mới            | ✅ Hoàn tất  |
| `cochin`       | Cập nhật document           | ✅ Hoàn tất  |
| `demlet`       | Xoá document                | ✅ Hoàn tất  |
| `madeco`       | Tạo collection              | ✅ Hoàn tất  |
| `delco`        | Xoá collection              | ✅ Hoàn tất  |
| `skill`        | Liệt kê collections / info  | ✅ Hoàn tất  |
| `ginan`        | Bắt đầu transaction         | ⚠️ Parse OK, no-op (single-user MVP) |
| `cometi`       | Xác nhận transaction        | ⚠️ Parse OK, no-op |
| `tulaberk`     | Huỷ transaction             | ⚠️ Parse OK, no-op |
| `usf`          | Chọn database               | ⚠️ Parse OK, no-op (single-db MVP) |
| `gomail`       | Tổng hợp / aggregate        | ⚠️ Parse OK, chưa execute |
| `madecoidu`    | Tạo index                   | ⚠️ Parse OK, chưa execute |
| `delecoidu`    | Xoá index                   | ⚠️ Parse OK, chưa execute |
| `exepanus`     | Xem query plan / explain    | ⚠️ Parse OK, chưa execute |

#### Clause (Modifiers)

| Clause       | Mô tả                       | SQL tương đương | Trạng thái  |
| ------------ | ---------------------------- | --------------- | ----------- |
| `haar`       | Điều kiện lọc                | WHERE           | ✅ Hoàn tất  |
| `orange bi`  | Sắp xếp (multi-field)       | ORDER BY        | ✅ Hoàn tất  |
| `lime`       | Giới hạn kết quả            | LIMIT           | ✅ Hoàn tất  |
| `skopan`     | Bỏ qua N kết quả            | SKIP / OFFSET   | ✅ Hoàn tất  |
| `gremb bi`   | Nhóm kết quả                | GROUP BY        | ⚠️ Parse OK, chưa execute |

#### Operators so sánh

| Operator | Mô tả                    | SQL tương đương | Trạng thái  |
| -------- | ------------------------- | --------------- | ----------- |
| `$lh`    | Nhỏ hơn                   | `<`             | ✅ Hoàn tất  |
| `$bh`    | Lớn hơn                   | `>`             | ✅ Hoàn tất  |
| `$lhb`   | Nhỏ hơn hoặc bằng        | `<=`            | ✅ Hoàn tất  |
| `$bhb`   | Lớn hơn hoặc bằng        | `>=`            | ✅ Hoàn tất  |
| `$bg`    | Bằng                      | `=`             | ✅ Hoàn tất  |
| `$kc`    | Khác                      | `!=`            | ✅ Hoàn tất  |

#### Operators danh sách & tồn tại

| Operator | Mô tả                    | SQL tương đương | Trạng thái  |
| -------- | ------------------------- | --------------- | ----------- |
| `$tg`    | Nằm trong list            | IN              | ⚠️ Tokenize OK, chưa execute |
| `$ktg`   | Không nằm trong list      | NOT IN          | ⚠️ Tokenize OK, chưa execute |
| `$tntt`  | Field tồn tại             | EXISTS          | ✅ Hoàn tất  |
| `$xau`   | Tìm substring             | LIKE            | ✅ Hoàn tất  |

#### Operators logic

| Operator | Mô tả      | SQL tương đương | Trạng thái  |
| -------- | ----------- | --------------- | ----------- |
| `$vand`  | Và          | AND             | ✅ Hoàn tất  |
| `$vor`   | Hoặc        | OR              | ✅ Hoàn tất  |
| `$vnot`  | Phủ định    | NOT             | ⚠️ Tokenize OK, chưa execute |

#### Operators giá trị (Update)

| Operator   | Mô tả                    | MongoDB tương đương | Trạng thái  |
| ---------- | ------------------------- | ------------------- | ----------- |
| `$quy`     | Gán giá trị mới           | `$set`              | ✅ Hoàn tất  |
| `$don`     | Thêm vào array            | `$push`             | ⚠️ Tokenize + parse OK, chưa execute |
| `$loi`     | Xoá khỏi array            | `$pull`             | ⚠️ Tokenize + parse OK, chưa execute |
| `$rasoat`  | Join collection khác      | `$lookup`           | ⚠️ Tokenize OK, chưa execute |

#### Aggregation functions

| Function | Mô tả               | SQL tương đương | Trạng thái  |
| -------- | -------------------- | --------------- | ----------- |
| `pou`    | Đếm                  | COUNT           | ⚠️ Tokenize + parse OK, chưa execute |
| `sep`    | Tổng                  | SUM             | ⚠️ Tokenize + parse OK, chưa execute |
| `awr`    | Trung bình            | AVG             | ⚠️ Tokenize + parse OK, chưa execute |
| `mie`    | Giá trị nhỏ nhất     | MIN             | ⚠️ Tokenize + parse OK, chưa execute |
| `maf`    | Giá trị lớn nhất     | MAX             | ⚠️ Tokenize + parse OK, chưa execute |

---

### Cú pháp chi tiết

#### Đọc data ✅

```
hugo> funden users
hugo> funden users haar age $bh 18
hugo> funden users haar age $bh 18 $vand city $bg "HN"
hugo> funden users haar age $bh 18 orange bi age desc lime 10 skopan 20
hugo> funden users haar name $xau "Ali"
hugo> funden users haar bio $tntt
```

Chưa implement:

```
hugo> funden users haar tags $tg "admin"          -- $tg chưa execute
hugo> funden users haar score $tg [80, 90, 100]   -- list syntax chưa parse
```

#### Ghi data ✅

Đơn document:

```
hugo> vietinfo users { name: "Alice", age: 20, city: "HN" }
```

Chưa implement — batch insert (multi-doc cùng lúc):

```
hugo> vietinfo users [                             -- chưa parse array of docs
        { name: "Alice", age: 20 },
        { name: "Bob",   age: 22 }
      ]
```

#### Cập nhật ✅

```
hugo> cochin users haar id $bg 1 $quy age 21
hugo> cochin users haar age $lh 18 $quy status "minor"
```

Chưa implement:

```
hugo> cochin users haar id $bg 1 $quy address.city "HCM"   -- dotted path chưa hỗ trợ
hugo> cochin users haar id $bg 1 $don tags "vip"            -- $don chưa execute
hugo> cochin users haar id $bg 1 $loi tags "guest"          -- $loi chưa execute
```

#### Xoá ✅

```
hugo> demlet users haar id $bg 1
hugo> demlet users haar age $lh 13
```

#### Collection management ✅

```
hugo> madeco users
hugo> delco users
hugo> skill
hugo> skill users
```

#### Index ⚠️ (parse OK, chưa execute)

```
hugo> madecoidu users.age
hugo> madecoidu users.address.city
hugo> madecoidu users.age, users.city
hugo> delecoidu users.age
```

#### Join ⚠️ (tokenize OK, chưa execute)

```
hugo> funden orders haar user_id $bg 1
      $rasoat user từ users on user_id $bg users.id
```

#### Aggregation ⚠️ (parse OK, chưa execute)

```
hugo> gomail orders gremb bi user_id pou total
hugo> gomail orders gremb bi city sep total, awr total
```

#### Transaction ⚠️ (parse OK, no-op MVP — auto-commit per operation)

```
hugo> ginan
hugo>   vietinfo orders { user_id: 1, total: 500 }
hugo>   cochin users haar id $bg 1 $quy balance 400
hugo> cometi

hugo> ginan
hugo>   ...
hugo> tulaberk
```

> **Lưu ý MVP**: Mỗi vietinfo/cochin/demlet tự động là 1 transaction
> riêng (auto-commit). WAL ghi BEGIN → UPDATE → COMMIT cho mỗi
> operation. ginan/cometi/tulaberk được chấp nhận bởi parser nhưng
> không tạo scope transaction thực sự.

#### Quản lý DB ⚠️ (parse OK, limited)

```
hugo> usf mydb                                     -- parse OK, no-op (single-db)
hugo> skill                                        -- ✅ list collections
hugo> skill users                                  -- ✅ document count
hugo> exepanus funden users haar age $bh 18        -- parse OK, chưa execute
```

#### Sắp xếp nhiều field ✅

```
hugo> funden users haar age $bh 18 orange bi age desc, name asc
```

---

### Format kết quả trả về

Mọi câu lệnh đều trả về cùng format:

**CLI mode** (hugo_disk):

```
ok  [data]           — thành công
err [code] [message] — lỗi
```

**HTTP / Web UI mode** (hugo_serve):

```json
{ "ok": true,  "count": 3, "docs": [...], "info": "..." }
{ "ok": false, "err_code": "NOT_FOUND", "err_msg": "no document matches condition" }
```

#### Ví dụ CLI

```
hugo> funden users haar age $bh 18
ok 3 documents
{ id: 1, name: "Alice", age: 20 }
{ id: 2, name: "Bob",   age: 22 }
{ id: 3, name: "Carol", age: 25 }

hugo> vietinfo users { name: "Dave" }
ok inserted id=4

hugo> funden users haar id $bg 99
ok 0 documents

hugo> cochin users haar id $bg 99 $quy age 20
err NOT_FOUND "no document matches condition"

hugo> skill
ok collections: users, orders

hugo> skill users
ok collection users: 100 documents
```

#### Ví dụ HTTP

```
POST /query
Body: funden users haar age $bh 18 lime 2

Response:
{
  "ok": true,
  "count": 2,
  "docs": [
    { "id": 1, "name": "Alice", "age": 20, "city": "HN" },
    { "id": 2, "name": "Bob",   "age": 22, "city": "HCM" }
  ]
}
```

---

### Bulk operations (ngoài HugoQL)

Ngoài query language, HUGO DB hỗ trợ 2 cơ chế thao tác hàng loạt:

#### Import JSONL ✅

Import file JSON Lines vào collection. Mỗi dòng 1 JSON object.
Collection tự tạo nếu chưa tồn tại.

**CLI:**

```bash
hugo_disk mydb.hugo --import data.jsonl collection_name
```

**HTTP:**

```
POST /import?coll=users
Content-Type: application/x-ndjson
Body:
{"name":"Alice","age":20}
{"name":"Bob","age":22}
...

Response:
{
  "ok": true,
  "coll": "users",
  "lines_read": 5000,
  "docs_inserted": 5000,
  "parse_errors": 0,
  "insert_errors": 0,
  "elapsed_sec": 1.450
}
```

**JSONL parser hỗ trợ:**
- String với escape: `\"`, `\\`, `\n`, `\r`, `\t`, `\uXXXX` (→ UTF-8)
- Number (integer + float)
- Boolean: `true` / `false`
- Null: `null`
- Nested object / array: field bị **bỏ qua** (skip, không lỗi) — flat schema only

#### Batch query ✅

Chạy nhiều HugoQL query cùng lúc, đo timing từng query + aggregate stats.

**CLI:**

```bash
hugo_disk mydb.hugo --run queries.hugoql
```

Output:

```
  [   0.16 ms] funden users                       → ok 100 docs
  [   0.08 ms] funden users haar age $bh 26       → ok 42 docs
  [   0.01 ms] skill users                        → ok collection users: 100 documents

  ----------------------------------------
  3 queries · 3 ok · 0 err · 0.001s total
  avg=0.079ms  min=0.006ms  max=0.157ms
  p50=0.076ms  p95=0.157ms  p99=0.157ms
```

**HTTP:**

```
POST /batch
Content-Type: text/plain
Body:
funden users
funden users haar age $bh 25
skill users

Response:
{
  "ok": true,
  "total": 3,
  "ok_count": 3,
  "err_count": 0,
  "total_sec": 0.001,
  "avg_ms": 0.167,
  "p50_ms": 0.138,
  "p95_ms": 0.398,
  "p99_ms": 0.398,
  "results": [
    { "query": "funden users", "ms": 0.398, "result": { "ok": true, "count": 100, ... } },
    ...
  ]
}
```

**Batch file format:**
- Mỗi dòng 1 query
- `--` hoặc `#` đầu dòng = comment (bỏ qua)
- Dòng trống = bỏ qua
- `;` cuối dòng = optional (tự strip)

---

### Kiến trúc hệ thống

#### Storage engine

```
File .hugo (binary, page-based):
  Page 0:      Header (magic 0x48554755, version, page_size 4096, page_count)
  Page 1:      META (collection catalog: names + index page pointers)
  Page 2..N:   Index pages (doc_id → page_id mapping)
  Page N+1..:  Data pages (PAGE_TYPE_DOC, 1 document / page, max 4070 bytes)

Mỗi page có CRC32 checksum — phát hiện corruption ngay khi đọc.
```

#### WAL (Write-Ahead Log)

```
File .hugolog:
  Mỗi write operation → WAL record TRƯỚC khi ghi data page:
    BEGIN(tx_id) → UPDATE(page_id, before_image, after_image) → COMMIT(tx_id) → fsync

  Startup: nếu .hugolog có entries → tự động chạy ARIES recovery:
    Pass 1: scan (phân loại committed / aborted / loser)
    Pass 2: REDO (apply after_image cho committed tx)
    Pass 3: UNDO (apply before_image cho loser tx)

  Clean close → truncate WAL (size = 0)
```

#### Binaries

| Binary         | Mô tả                                    |
| -------------- | ----------------------------------------- |
| `hugo`         | CLI REPL (in-memory, không persist)       |
| `hugo_disk`    | CLI REPL + --import + --run (disk-backed) |
| `hugo_serve`   | HTTP server + Web UI (disk-backed)        |

#### HTTP endpoints (hugo_serve)

| Method | Path           | Mô tả                          |
| ------ | -------------- | ------------------------------- |
| GET    | `/`            | Web UI (embedded HTML, 39KB)    |
| GET    | `/health`      | DB status JSON                  |
| GET    | `/collections` | List collections + counts       |
| POST   | `/query`       | Execute 1 HugoQL query          |
| POST   | `/import`      | Bulk import JSONL (?coll=name)  |
| POST   | `/batch`       | Execute multiple queries + timing |

#### Web UI (MongoDB Compass-style)

| Tab        | Chức năng                                                |
| ---------- | -------------------------------------------------------- |
| Overview   | Database stats, collection table                         |
| Documents  | Browse documents, pagination, list/table view, sort      |
| Query      | HugoQL editor, Ctrl+Enter, list/table result view        |
| Batch      | Multi-query editor, timing p50/p95/p99                   |
| Import     | Drag-drop JSONL, paste, collection auto-create           |

---

### Tổng kết trạng thái

| Tầng               | Implemented | Tổng | Tỷ lệ |
| ------------------- | ----------- | ---- | ------ |
| Verbs               | 7           | 15   | 47%    |
| Clauses             | 4           | 5    | 80%    |
| So sánh operators   | 6           | 6    | 100%   |
| Logic operators     | 2           | 3    | 67%    |
| List/exists ops     | 2           | 4    | 50%    |
| Update operators    | 1           | 4    | 25%    |
| Agg functions       | 0           | 5    | 0%     |
| **Tổng keywords**   | **22**      | **42** | **52%** |

> **Lưu ý**: Tất cả 42 keywords đều được **tokenize** thành công.
> 35 keywords được **parse** thành AST. 22 keywords được **execute**
> đầy đủ trên DiskDB engine. Các keyword còn lại trả về
> `err NOT_IMPLEMENTED "deferred to later phase"` thay vì crash.

---

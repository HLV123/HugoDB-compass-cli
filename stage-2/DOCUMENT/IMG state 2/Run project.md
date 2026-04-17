### **Khởi chạy và Sử dụng**

#### **Lệnh thực thi hệ thống**
Mở terminal và di chuyển vào thư mục dự án để chạy các lệnh sau:

```powershell
# Di chuyển vào thư mục dự án
cd hugo-db-stage-2-code
chcp 65001
mingw32-make serve
mingw32-make cli_disk
./hugo_serve.exe mydb.hugo 7777
```

#### **Truy cập giao diện Web**
Sau khi server đã chạy, hãy mở trình duyệt và truy cập theo đường dẫn:

> **Địa chỉ:** [http://127.0.0.1:7777/](http://127.0.0.1:7777/)

---

#### **Hướng dẫn sử dụng (HDSD)**

**Quy trình Import:** 1. Truy cập vào mục **Import** trên giao diện web.

**Lưu ý quan trọng:** Bạn cần nhập **tên database** trước khi tiến hành chọn và tải lên file dữ liệu `.jsonl`.

**Sử dụng dữ liệu mẫu:**

* Nếu bạn chọn file `sample`, hãy nhập tên database là **`employees`**. 

* Việc đặt tên này giúp đảm bảo tính tương thích với các câu truy vấn (query) mẫu đã được thiết lập sẵn trong hệ thống.
# Đặc tả Cú pháp PNH (Black Panther) — v0.4 draft

> **Trạng thái:** Bản nháp cập nhật. Compiler và runtime hiện được viết bằng C++20; không phải mọi tính năng đều được hỗ trợ trên bytecode VM.

## 1. Khai báo biến & hằng số
```pnh
# Tương thích với kiểu gán cũ: tự khai báo biến mutable và suy luận kiểu
name = "Black Panther"
count = 0
count += 1

# Hằng số bất biến
const VERSION = 1.0

# Khai báo tường minh, suy luận kiểu từ giá trị khởi tạo
let app_name = "Black Panther"  # bất biến
var request_count = 0           # có thể gán lại

# Có thể ghi kiểu tường minh cho let và var
let max_clients: int = 128
var active_clients: int = 0

# Dạng khai báo có kiểu cũ vẫn được giữ và mặc định mutable
port: int = 8080

# Khai báo collection có kiểu phần tử
var scores: list<float> = [0.12, 0.88]
var confidence: map<str, float> = {"cat": 0.12, "dog": 0.88}
scores[0] = 0.2
```

`let` không cho phép gán lại tên biến sau khi khai báo; `var` cho phép gán lại. Cả hai yêu cầu giá trị khởi tạo. `const` vẫn là dạng khai báo hằng hiện có. Gán tên lần đầu không có từ khóa như `count = 0` tiếp tục được hỗ trợ để tương thích với các ví dụ cũ.

`list<T>` khai báo kiểu phần tử; `map<K, V>` khai báo kiểu khóa và giá trị. Compiler suy luận kiểu từ literal, hỗ trợ truy xuất chỉ số có kiểu và kiểm tra kiểu khi cập nhật phần tử. Đây là kiểm tra tĩnh có giới hạn; giá trị `any` vẫn cho phép xử lý động và runtime chưa cưỡng chế generic ở thời điểm chạy.

## 2. Kiểu khai báo khác

```pnh
def double(value: int) as int => value * 2

struct Point:
    x: float
    y: float

class Counter:
    value: int
    def increment(self):
        self.value += 1
```

Hỗ trợ lớp hiện còn giới hạn theo interpreter; không suy ra rằng mọi cú pháp lớp đều biên dịch được sang `.pnhc`.

## 3. Biên dịch & Thực thi
- Chạy trực tiếp: `pnh run examples/hello.pnh`
- Biên dịch ra bytecode nhị phân `.pnhc`: `pnh build examples/hello.pnh`
- Chạy file `.pnhc`: `pnh run build/hello.pnhc`

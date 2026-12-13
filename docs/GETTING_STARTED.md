# Bắt đầu học PNH

PNH là một ngôn ngữ lập trình đang được phát triển. Bạn viết lệnh trong tệp `.pnh`, sau đó dùng chương trình PNH để kiểm tra hoặc chạy tệp. Hướng dẫn này đi từ chương trình đầu tiên đến biến và hàm. PNH vẫn ở giai đoạn alpha, nên một số tính năng còn thử nghiệm.

## 1. Chương trình đầu tiên

```pnh
name = "Lan"
print("Xin chào, {name}!")
```

`name = "Lan"` lưu chữ `Lan` vào một biến tên là `name`. `print(...)` in nội dung ra màn hình. `{name}` được thay bằng giá trị đang lưu trong biến. Ví dụ đầy đủ hơn nằm trong `examples/hello.pnh`.

## 2. Chuẩn bị trên Windows

Cần có PowerShell và trình biên dịch C++ `g++` trên `PATH` (ví dụ MSYS2 UCRT64). Mở PowerShell tại thư mục gốc PNH — nơi có `build.ps1` — rồi chạy:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

Lệnh này tạo `build/pnh.exe` để chạy PNH và `build/pnh_tests.exe` để kiểm tra chính dự án. Nếu báo không tìm thấy `g++`, hãy cài đặt/cấu hình trình biên dịch để lệnh `g++ --version` chạy được rồi build lại.

## 3. Chạy và kiểm tra chương trình

```powershell
.\build\pnh.exe run examples\hello.pnh
.\build\pnh.exe check examples\hello.pnh
```

`run` thực thi chương trình. `check` kiểm tra cú pháp và kiểu mà không chạy. Muốn chạy tệp của bạn, thay `examples\hello.pnh` bằng đường dẫn tới tệp, ví dụ `hello.pnh`.

## 4. Biến: lưu dữ liệu để dùng lại

```pnh
const greeting: str = "Xin chào"
let person: str = "Lan"
var visits: int = 0

visits += 1
print("{greeting}, {person}! Lần thứ {visits}")
```

`const` tạo hằng số; `let` tạo biến không thể gán lại; `var` tạo biến có thể đổi giá trị. `str` là kiểu chữ, `int` là kiểu số nguyên. Có thể bỏ phần ghi kiểu để PNH tự suy ra từ giá trị ban đầu. Cách viết cũ `person = "Lan"` vẫn được hỗ trợ.

## 5. Hàm: gom lệnh để dùng lại

```pnh
def double(number: int) as int:
    return number * 2

print(double(4))  # in ra 8
```

`def` bắt đầu khai báo hàm. `number` là dữ liệu đầu vào; `return` trả kết quả. Dòng thụt vào bên dưới `def` là phần thân hàm.

## 6. Thử thêm

- Mở REPL để nhập lệnh từng dòng: `.\build\pnh.exe repl` (gõ `exit` để thoát).
- Xem các ví dụ trong thư mục `examples/`.
- Chạy bộ kiểm thử của dự án: `.\build\pnh_tests.exe`.
- Đọc [đề xuất cú pháp](SYNTAX_PROPOSAL.md) khi đã quen với phần cơ bản.

## 7. Thử tính toán tensor cho AI trên CPU

PNH đang tập trung thử nghiệm tính toán số và các bước nền tảng cho AI trên CPU. Chạy ví dụ phân loại nhỏ:

```powershell
.\build\pnh.exe run examples\tiny_classifier.pnh
```

Ví dụ tạo tensor đầu vào và trọng số, tính `inputs @ weights`, đổi logits thành xác suất bằng softmax, rồi tính lớp dự đoán và loss. Đây chỉ là bước suy luận với trọng số có sẵn; PNH hiện chưa tự động tính gradient hoặc huấn luyện mô hình hoàn chỉnh. Mở [`examples/tiny_classifier.pnh`](../examples/tiny_classifier.pnh) để xem mã nguồn.

Muốn xem một mô hình thật sự cập nhật trọng số, chạy ví dụ hồi quy tuyến tính:

```powershell
.\build\pnh.exe run examples\linear_regression_train.pnh
```

Chương trình học quan hệ `y = 2*x + 1` bằng batch gradient descent, vòng lặp và phép toán số thông thường của PNH. Gradient được viết tường minh trong ví dụ; đây chưa phải tính năng tự động đạo hàm.

PNH cũng hỗ trợ cộng một tensor bias dạng `1 x N` vào từng hàng của một batch. Chạy [`examples/batch_linear_layer.pnh`](../examples/batch_linear_layer.pnh) để xem nhân ma trận, cộng bias dùng chung, ReLU, softmax và loss trong một lớp tuyến tính.

Một số tính năng nâng cao chỉ chạy bằng interpreter, chưa chạy được trên bytecode VM. Hãy xem [tình trạng dự án](../PROJECT_STATUS.md) và từng ví dụ để biết giới hạn cụ thể. `pnh_tests.exe` kiểm tra dự án PNH, không phải bước bắt buộc để chạy chương trình của bạn.


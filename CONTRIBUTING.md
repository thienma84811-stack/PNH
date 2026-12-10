# Contributing to PNH

Thanks for taking an interest in PNH. The project is experimental, so clear reports and small, focused contributions are especially helpful.

## Before opening an issue

- Check [known issues](KNOWN_ISSUES.md) and search existing issues for the same problem.
- Include the PNH revision or commit, Windows version, `g++ --version`, exact command, and the smallest `.pnh` program that reproduces the issue.
- Say whether the program was run through the default command or `--interp`.
- Remove passwords, access tokens, personal files, and other private data from logs and examples.

## Build and verify locally

The current build is Windows-oriented and requires PowerShell and a C++20-capable `g++` on `PATH`.

```powershell
powershell -ExecutionPolicy Bypass -File .\verify.ps1
```

This rebuilds the CLI and tests, runs the native and CLI checks, and checks/runs the runnable examples. If you change the language implementation, include a focused regression case where practical. Keep the test report accurate about what was and was not checked.

## Proposing changes

- Prefer small changes with one clear purpose.
- Update both Vietnamese and English guides when user-visible behavior changes.
- Update `KNOWN_ISSUES.md`, `PROJECT_STATUS.md`, or `TEST_REPORT.md` when the project's capabilities or verification status changes.
- Do not describe a feature as supported by the VM unless it has been implemented and verified there.
- For performance claims, include the exact workload, correctness check, build flags, hardware, and repeatable measurements. Avoid broad claims based on a single benchmark.
- Do not include generated executables, bytecode, secrets, or unrelated files.

## Pull requests

Explain the user-visible problem, summarize the change, list the checks you ran, and note platform or interpreter/VM limitations. Maintainers may ask for revisions or defer a proposal while the project is still evolving.

## Code of conduct

Be respectful, patient, and constructive. Critique code and ideas without attacking people. Do not post anyone's private information. Reports of abuse or safety issues can be sent privately to the project maintainer rather than posted publicly.

---

# Đóng góp cho PNH

Cảm ơn bạn đã quan tâm đến PNH. Dự án còn thử nghiệm nên báo lỗi rõ ràng và thay đổi nhỏ, tập trung sẽ rất hữu ích.

## Trước khi tạo issue

- Xem [các giới hạn đã biết](KNOWN_ISSUES.md) và tìm issue trùng lặp.
- Ghi phiên bản/commit PNH, phiên bản Windows, kết quả `g++ --version`, lệnh chạy chính xác và ví dụ `.pnh` nhỏ nhất tái hiện lỗi.
- Cho biết bạn chạy bằng lệnh mặc định hay `--interp`.
- Xóa mật khẩu, access token, tệp cá nhân và dữ liệu riêng tư khỏi log/ví dụ.

## Build và kiểm tra trên máy

Bản build hiện tại dành cho Windows và cần PowerShell cùng `g++` hỗ trợ C++20 trên `PATH`.

```powershell
powershell -ExecutionPolicy Bypass -File .\verify.ps1
```

Lệnh này build lại CLI và test, chạy kiểm tra native/CLI, rồi kiểm tra và chạy các ví dụ sử dụng được. Nếu sửa phần thực thi ngôn ngữ, hãy thêm ca hồi quy tập trung khi phù hợp. Ghi chính xác phần đã và chưa được kiểm tra trong báo cáo.

## Đề xuất thay đổi

- Ưu tiên thay đổi nhỏ, có mục đích rõ ràng.
- Cập nhật cả hướng dẫn tiếng Việt và tiếng Anh khi hành vi người dùng thay đổi.
- Cập nhật `KNOWN_ISSUES.md`, `PROJECT_STATUS.md` hoặc `TEST_REPORT.md` khi năng lực hay trạng thái kiểm tra thay đổi.
- Không ghi một tính năng là được VM hỗ trợ nếu chưa được triển khai và kiểm chứng trên VM.
- Với tuyên bố tốc độ, ghi workload, kiểm tra kết quả, cờ build, phần cứng và phép đo có thể lặp lại. Tránh kết luận chung từ một benchmark.
- Không thêm executable, bytecode sinh ra, bí mật hay tệp không liên quan.

## Pull request

Nêu vấn đề ảnh hưởng người dùng, tóm tắt thay đổi, liệt kê kiểm tra đã chạy và ghi rõ giới hạn nền tảng hoặc interpreter/VM. Người duy trì có thể đề nghị chỉnh sửa hoặc để đề xuất lại sau khi dự án ổn định hơn.

## Quy tắc ứng xử

Tôn trọng, kiên nhẫn và góp ý xây dựng. Phê bình mã nguồn và ý tưởng, không công kích con người. Không đăng thông tin riêng tư của người khác. Có thể báo riêng cho người duy trì nếu gặp vấn đề về quấy rối hoặc an toàn.

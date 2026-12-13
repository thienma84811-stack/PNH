# PNH — Danh mục tính năng

**Phiên bản được tài liệu dự án ghi nhận:** `0.4.0-alpha` — Black Panther  
**Ngày lập:** 2026-12-09  
**Mục đích:** kiểm kê trạng thái dựa trên mã nguồn hiện có, bộ kiểm thử và tài liệu dự án. Đây là ảnh chụp trạng thái, không phải cam kết tính năng cho bản phát hành.

## Cách đọc trạng thái

- **Implemented — đã triển khai và có bằng chứng kiểm thử:** chức năng có trong mã và nằm trong phạm vi báo cáo kiểm thử lịch sử hoặc test case hiện có. Điều này không đồng nghĩa mọi trường hợp đều đã được kiểm thử.
- **In Progress — có mã/prototype nhưng còn thiếu kiểm thử, tích hợp hoặc khả năng sử dụng đầy đủ:** không được hiểu là ổn định hay sẵn sàng sản xuất.
- **Planned — đã nêu trong roadmap nhưng chưa triển khai đầy đủ.**
- **Proposed — chưa thấy mã triển khai hoặc cam kết cụ thể trong roadmap; cần nghiên cứu/định nghĩa thêm.**

Khi chỉ có token trong lexer, một dòng trong tài liệu, ví dụ, hoặc mục roadmap, điều đó **không** được tính là triển khai. Phiên bản mục tiêu cụ thể chưa được ấn định trừ khi ghi rõ trong roadmap; “Phase N” là giai đoạn dự kiến, không phải số phiên bản.

## 1. Tổng quan

PNH là ngôn ngữ đa mục đích thử nghiệm, hiện ở alpha. Frontend sản phẩm, type checker, interpreter, bytecode compiler, VM và các host module chính được viết bằng C++20. PNH có thể chạy mã `.pnh` bằng interpreter hoặc biên dịch sang bytecode `.pnhc` cho PNH VM. `.pnhc` không phải executable độc lập: vẫn cần chương trình/runtime PNH để chạy.

Mục tiêu thiết kế là ngôn ngữ đa mục đích, với ưu tiên cho hệ thống, dữ liệu và networking. Trạng thái mã hiện tại còn ở giai đoạn thử nghiệm: networking chỉ có API HTTP đồng bộ sơ khai trên Windows; xử lý số hiện có tensor 2D cơ bản chạy trong interpreter. Không có bằng chứng benchmark cho thấy PNH nhanh hơn C++, Python hoặc Rust. PNH chưa self-host.

### Ưu tiên theo vai trò

| Nhóm | Vai trò hiện tại | Trạng thái tổng quát |
|---|---|---|
| Core Features | Cú pháp, kiểu dữ liệu, frontend, interpreter, bytecode/VM, diagnostics | Phần lõi có mã; một tập con đã được kiểm thử lịch sử |
| Main Features | Lõi ngôn ngữ, xử lý dữ liệu và networking | Tensor 2D cơ bản có test; matmul lớn được chia hàng chạy đa lõi; networking HTTP có mã nhưng thiếu kiểm thử tự động và rất giới hạn |
| Supporting Features | Filesystem, machine info, OOP prototype, màu/ảnh | Có API; một số đã test, các bổ sung mới chưa có bằng chứng test |
| Advanced Features | GPU, cloud, distributed systems, bảo mật nâng cao | Chủ yếu Planned hoặc Proposed |
| Ecosystem Features | CLI, build script, native test harness, tài liệu | Một số đã hoạt động; package manager, formatter, debugger, IDE chưa có |

## 2. Nền tảng ngôn ngữ (Core Features)

### 2.1 Cú pháp và cấu trúc

| Tính năng | Mô tả / vai trò | Trạng thái | Phụ thuộc | Phiên bản dự kiến | Bằng chứng / ghi chú |
|---|---|---|---|---|---|
| Lexer | Nhận diện literal, identifier, keyword, toán tử, comment, newline và indentation | Implemented (phạm vi cơ bản) | C++20 frontend | Đã có trong alpha | `src/lexer/`; các test tích hợp chạy qua lexer; `TEST_REPORT.md` |
| Indentation và block | Dùng `Indent`/`Dedent` để biểu diễn block theo thụt lề | Implemented | Lexer, parser | Đã có trong alpha | `src/lexer/token.hpp`, parser và test chương trình nhiều dòng |
| Parser và AST | Recursive-descent/precedence parser tạo AST cho expression và statement được hỗ trợ | Implemented (phạm vi cơ bản) | Lexer | Đã có trong alpha | `src/parser/`, `src/parser/ast.hpp`; tests syntax/runtime |
| Literal và string interpolation | Số nguyên, số thực, chuỗi, boolean, `None`, chuỗi nội suy `{expr}` | Implemented (phạm vi cơ bản) | Lexer, parser, interpreter/VM | Đã có trong alpha | Test `For Range & String Interpolation`; VM round-trip test |
| List và map literal | List đã test; VM map literal, tra cứu/gán index và lưu/tải bytecode có test hiện hành | In Progress | Parser, runtime values, VM | Chưa xác định | `test_bytecode_vm_maps_and_checked_indexing`; map dot access vẫn chưa được thêm vào VM |
| Biến kiểu cũ | Gán lần đầu như `x = 10` tạo binding có thể cập nhật; toán tử gán kết hợp | Implemented | Parser, type checker, interpreter/VM | Đã có trong alpha | `test_variables_and_arithmetic` |
| `const` | Khai báo binding bất biến | Implemented (phạm vi cơ bản) | Parser, type checker/interpreter | Đã có trong alpha | `test_const_error_code` xác nhận chặn gán lại và mã lỗi |
| `let` / `var` | Binding bất biến / mutable, có initializer; có thể chú thích kiểu | In Progress | Lexer, parser, type checker, runtime | Chưa xác định | Có mã trong source và docs; `PROJECT_STATUS.md` ghi chưa được báo cáo test lịch sử |
| Khai báo kiểu cũ | `name: int = value`; tương thích với cú pháp trước | Implemented (phạm vi cơ bản) | Parser, checker | Đã có trong alpha | `docs/SYNTAX_PROPOSAL.md`; test mismatch kiểu |
| Kiểu dữ liệu | Runtime có `None`, bool, int, float, str, list, map, range, function, struct/class, tensor, image, managed pointer và native function | In Progress | Interpreter/runtime | Chưa xác định | `Value::Variant` trong `src/interp/interpreter.hpp`; không phải mọi loại đều dùng được trong VM |
| Type system | Có annotation cơ bản, suy luận một phần, symbol scope và diagnostics mismatch | Implemented (phạm vi cơ bản) | Parser, semantic checker | Đã có trong alpha | `test_type_mismatch_error`; `src/sema/type_checker.cpp` |
| Kiểu `any` / dynamic runtime values | Runtime dùng variant và checker có kiểu tổng quát `any`; mức đảm bảo tĩnh hạn chế | In Progress | Type checker, interpreter | Chưa xác định | Source; không tương đương hệ thống kiểu an toàn/bảo đảm của Rust |
| Toán tử số học | `+ - * / %`, unary `-`, gán kết hợp `+= -= *= /=` | Implemented (phạm vi cơ bản) | Parser, interpreter/VM | Đã có trong alpha | Tests Variables & Arithmetic, recursive Fibonacci, VM round-trip |
| So sánh / logic | `== != < <= > >=`, `and`, `or`, `not`, short-circuit trong compiler/interpreter | Implemented (phạm vi cơ bản) | Parser, interpreter/VM | Đã có trong alpha | Test loops/logic, VM round-trip |
| Range và toán tử tensor `@` | Range `..`; `@` dùng cho nhân ma trận tensor | Implemented (phạm vi cơ bản) | Parser, interpreter; range còn có VM | Đã có trong alpha | Range test; Tensor MatMul/ReLU test |
| Điều kiện | `if`, `elif`, `else` | Implemented (phạm vi cơ bản) | Parser, interpreter/VM | Đã có trong alpha | Test control flow và VM round-trip |
| Vòng lặp | `while`, `for ... in ...`; `break`, `continue`; range-loop có bằng chứng test | Implemented (phạm vi cơ bản) | Parser, interpreter/VM | Đã có trong alpha | `test_for_range_and_interp`, `test_while_break_continue` |
| Hàm | `def`, tham số/return annotation, `return`, arrow body `=>`, đệ quy | Implemented (phạm vi cơ bản) | Parser, checker, interpreter/VM | Đã có trong alpha | Function recursion và one-line function tests |
| `fast def` | Cú pháp/metadata cho hàm “fast”; chưa có bằng chứng optimizer hoặc native fast path | In Progress | Parser, AST, interpreter | Chưa xác định | Test `machine + region + fast def` chỉ chứng minh chạy đúng kết quả |
| Modules / `use` | Nạp các module dựng sẵn trong runtime; không thấy package/module loader tổng quát cho thư viện PNH bên ngoài | In Progress | Runtime registry, interpreter | Chưa xác định | `register_builtin_module` trong `src/runtime/modules.cpp` |
| Struct và object | `struct` có field, tạo instance, truy cập member | Implemented (phạm vi cơ bản) | Parser, interpreter | Đã có trong alpha | `test_lists_and_structs` |
| Class / OOP | `class`, typed fields, instance methods, `self`, dot access | In Progress | Parser, interpreter | Chưa xác định | Có mã và ví dụ `oop_memory.pnh`; status nói chưa có test lịch sử/VM |
| Inheritance / traits | Lexer có token `trait`; không thấy triển khai trait/inheritance | Planned | Type system, parser, runtime | Phase 3; phiên bản chưa ấn định | `ROADMAP.md` nêu traits/inheritance |
| Functional programming | Có hàm, biểu thức, đệ quy; chưa có bộ tính năng FP đầy đủ như higher-order functions/closures đã xác nhận | In Progress | Function values, runtime | Chưa xác định | Functions được test; higher-order/closures nằm roadmap Phase 3 |
| Generics | Parametric/generic programming chưa được triển khai | Planned | Type checker, compiler, runtime | Phase 3; phiên bản chưa ấn định | `ROADMAP.md` gộp generics với traits/inheritance |
| Exception handling | `try/catch` bắt runtime error trong interpreter | Implemented (phạm vi cơ bản) | Parser, interpreter, diagnostics | Đã có trong alpha | `test_try_catch`; VM chưa có opcode try/catch |
| Regions | `region name:` tạo block/scope; không cấp phát arena hoặc kiểm tra lifetime | In Progress | Parser, interpreter | Chưa xác định | Region test; interpreter chỉ chạy block trong environment mới |
| Concurrency | Không có scheduler/thread/task runtime PNH | Planned | Runtime, async I/O | Phase 3; phiên bản chưa ấn định | Roadmap Phase 3 |
| `async` / `await` / `spawn` | Có một số keyword/token và cờ async trong AST; không có bằng chứng runtime bất đồng bộ hoàn chỉnh | In Progress (prototype cú pháp) | Parser, runtime scheduler | Chưa xác định | `token.hpp`, `FuncDeclStmt`; roadmap vẫn đánh dấu async runtime chưa làm |
| `match` | Có token nhưng không thấy parser/AST/runtime pattern matching | Proposed | Parser, type checker, runtime | Chưa xác định | Chỉ token trong `token.hpp`; không có trong roadmap hiện tại |

### 2.2 Built-ins của interpreter

| Built-in | Trạng thái | Ghi chú |
|---|---|---|
| `print`, `input` | In Progress | Có native implementation trong interpreter; không có test report riêng cho cả hai |
| `len`, `str`, `int`, `float`, `type`, `range`, `abs`, `push` | In Progress | Có implementation; mức hỗ trợ kiểu và edge cases cần đối chiếu source trước khi dựa vào |
| `min`, `max` | Chưa xác nhận trong runtime | Có tên đăng ký trong type checker; không thấy định nghĩa tương ứng trong danh sách interpreter built-ins. Không coi là API chạy được nếu chưa xác minh |
| `clock_ms` | Implemented (phạm vi cơ bản) | Đồng hồ elapsed đơn điệu; dùng trong source/test; không phải benchmark suite |

## 3. Compiler và Runtime (Core Features)

| Thành phần | Vai trò | Trạng thái | Phụ thuộc / phạm vi | Phiên bản dự kiến | Bằng chứng / ghi chú |
|---|---|---|---|---|---|
| AST | Node cho literal, expression, block, điều kiện, loops, hàm, struct/class, try/catch, region | Implemented (phạm vi cơ bản) | C++20 | Alpha | `src/parser/ast.hpp` |
| Semantic analysis | Scope, binding, annotation và lỗi kiểu cơ bản | Implemented (phạm vi cơ bản) | AST | Alpha | Test type mismatch và const reassignment |
| IR | Không thấy intermediate representation riêng giữa AST và bytecode | Proposed | Compiler redesign | Chưa xác định | Chưa có trong source/roadmap cụ thể |
| Bytecode ISA | Stack-oriented opcode set cho literal, locals/globals, arithmetic, logic, jumps, call/return, list/map/range/index | In Progress | Compiler/VM | Alpha | `src/vm/bytecode.hpp`; VM tests cover map and checked indexing; broader interpreter parity remains incomplete |
| Bytecode compiler | AST sang `.pnhc` in-memory/function proto; CLI `build` ghi file | Implemented (phạm vi cơ bản) | Parser, checker, VM | Alpha | VM round-trip test |
| Virtual machine | C++ stack VM thực thi bytecode | Implemented (phạm vi cơ bản) | `.pnhc`, PNH executable | Alpha | `test_bytecode_vm_and_pnhc_roundtrip` |
| `.pnhc` serialization | Định dạng nhị phân v2; loader đọc được v1/v2 | Implemented (phạm vi cơ bản) | C++ VM | Alpha | Save/load tests; kiểm tra tương thích file v1 hiện có; file không chạy độc lập |
| Interpreter | Tree-walking interpreter cho PNH source, hỗ trợ nhiều tính năng mới hơn VM | Implemented (phạm vi cơ bản) | AST, runtime | Alpha | Phần lớn tests chạy qua helper interpreter |
| Fallback interpreter | `run file.pnh` thử compile/VM, rồi fallback interpreter nếu compile thất bại | Implemented | CLI | Alpha | `src/cli/main.cpp`; cần `--interp` để chọn trực tiếp |
| JIT compilation | Không có JIT | Proposed | Native backend/runtime | Chưa xác định | Chỉ mục tiêu kiến trúc tương lai |
| Code optimization | Chưa thấy constant folding, dead-code elimination, inline caching hoặc optimizer pass | Planned | Compiler/IR | Phase 3; phiên bản chưa ấn định | `ROADMAP.md` |
| Garbage collection | Không có tracing GC | Proposed | Runtime memory manager | Chưa xác định | Không thấy triển khai |
| Memory management | C++ `shared_ptr` backing runtime; `memory` cung cấp handle heap có quản lý; chưa có ownership/borrow/ARC contract của ngôn ngữ | In Progress | Interpreter/runtime | Chưa xác định | `PointerVal`, module `memory`; roadmap ARC/ownership/arena chưa làm |
| Managed pointer API | `memory.alloc(value)`, `memory.read(handle)`, `memory.write(handle, value)`; handle tới value được runtime quản lý, không phải raw address | In Progress | Interpreter/runtime | Chưa xác định | Có mã/ví dụ; `PROJECT_STATUS.md` nói bổ sung chưa được test trong report lịch sử |
| Diagnostics | Mã lỗi, vị trí nguồn, nội dung lỗi và suggested fix; kiểm tra toán hạng số đã biết khi dùng phép toán số học và dấu âm | Implemented (phạm vi cơ bản) | Frontend/runtime | Alpha | `src/sema/type_checker.cpp` (PNH-E212, PNH-E213); chưa có coverage test riêng |
| Typed collections | `list<T>` và `map<K, V>` suy luận kiểu từ literal, kiểm tra tương thích khai báo, chỉ số và cập nhật phần tử; `any` vẫn dynamic | In Progress | Parser type syntax, type checker | Alpha | `src/sema/type_checker.cpp`; chưa có coverage test riêng |
| Standard math module | `use math`: pi/e, sqrt, trigonometry, exp/log, rounding, abs, pow, min/max/clamp; finite-input and domain checks | Implemented (interpreter) | Runtime native module | Alpha | `tests/test_main.cpp`; math module example; VM module path not yet supported |
| Standard string module | `use str`: trim, ASCII case conversion, contains/prefix/suffix checks, replace, split, join | Implemented (interpreter) | Runtime native module | Alpha | `tests/test_main.cpp`; `examples/string_core.pnh`; Unicode-aware case conversion not implemented |
| Random module | `use random`: seed, random, uniform, randint, choice, shuffle, sample | Implemented (interpreter) | C++ standard random | Alpha | `src/runtime/modules.cpp`; `examples/stdlib_random_stats.pnh`; no dedicated suite coverage yet |
| Statistics module | `use stats`: mean, median, population variance, standard deviation, min/max, min-max normalization | Implemented (interpreter) | Numeric list utilities | Alpha | `src/runtime/modules.cpp`; `examples/stdlib_random_stats.pnh`; no dedicated suite coverage yet |
| Self-host bootstrap | Lexer và expression parser viết bằng PNH là prototype tách rời, vẫn chạy trên C++ interpreter | In Progress | `fs`, list/string/runtime | Chưa xác định | `bootstrap/`, `docs/SELF_HOSTING.md`; chưa thay production frontend |

## 4. Networking (Main Features)

| Tính năng | Vai trò / phạm vi mã hiện tại | Trạng thái | Phụ thuộc | Phiên bản dự kiến | Bằng chứng / giới hạn |
|---|---|---|---|---|---|
| TCP/IP | Không có socket TCP/IP tổng quát trong API PNH; Winsock được gọi nội bộ bởi module web | Planned | Cross-platform socket layer | Phase 4; phiên bản chưa ấn định | Roadmap TCP/UDP sockets |
| HTTP client `web.get` | Gửi request HTTP GET đồng bộ tới IPv4 host/port/path, đọc response và trả phần body thô | In Progress | Windows Winsock2 | Chưa xác định | Có mã; không có test trong test suite; không phải REST client hoàn chỉnh |
| HTTP server `web.serve_once` | Server đồng bộ, xử lý một kết nối rồi dừng; trả body text | In Progress | Windows Winsock2 | Chưa xác định | Có mã; ví dụ server thử nghiệm nằm trong `drafts/`; không có test tự động |
| TCP/IP API tổng quát | Không có socket TCP tổng quát cho người dùng PNH | Planned | Cross-platform socket layer | Phase 4; phiên bản chưa ấn định | Roadmap TCP/UDP sockets |
| UDP | Chưa triển khai | Planned | Socket API | Phase 4 | `ROADMAP.md` |
| HTTPS / TLS | Chưa triển khai; HTTP module hiện không có TLS | Planned | TLS library, cert validation | Phase 4 | Roadmap network security |
| WebSocket | Chưa triển khai | Planned | Async networking, HTTP upgrade | Phase 4 | `ROADMAP.md` |
| REST API router | Chưa triển khai router/server framework | Planned | HTTP server, routing, JSON | Phase 4 | `ROADMAP.md` |
| Async networking | Chưa có event loop, async socket hoặc IOCP/epoll runtime | Planned | Concurrency runtime, socket layer | Phase 3–4 | Roadmap; architecture chỉ là mục tiêu |
| Synchronous networking | HTTP APIs đồng bộ mức sơ khai | In Progress | Winsock2 | Chưa xác định | Platform-limited; trên non-Windows host implementations fallback rỗng/false |
| Distributed networking | Không có service discovery, RPC hoặc distributed protocol | Planned | Async/TLS/network runtime | Phase 7; phiên bản chưa ấn định | Roadmap distributed systems |
| Cloud networking | Không có cloud network SDK hoặc deployment integration | Planned | Cloud/container và network security | Phase 7; phiên bản chưa ấn định | Roadmap cloud integration; chưa có mã |
| Authentication / authorization / rate limiting | Chưa triển khai middleware bảo mật | Planned | HTTP framework, crypto | Phase 4 | Roadmap |

**Giới hạn bảo mật:** HTTP host module không có bằng chứng TLS, chứng thực peer, auth, authorization, rate limiting hay kiểm soát header/body đầy đủ. Không nên dùng như server công khai hoặc nơi chứa dữ liệu nhạy cảm.

## 5. Tensor and Numerical Computing (Supporting Features)

| Tính năng | Vai trò / phạm vi | Trạng thái | Phụ thuộc | Phiên bản dự kiến | Bằng chứng / giới hạn |
|---|---|---|---|---|---|
| Tensor 2D | 2D tensors: constructors, shape, sum, mean, ReLU, transpose, list conversion, stable sigmoid/softmax, row-wise argmax, stable cross-entropy, MSE and MAE calculations, native CPU tiled matmul with row-parallel workers for large workloads, same-shape tensor addition, and `1xN` bias-row broadcasting over an `MxN` batch; @ and tensor plus remain interpreter operations | Implemented (small scope) | C++ runtime, interpreter | Alpha | Tensor core tests and latest TEST_REPORT.md run; batch bias example added |
| Tensor validation | Rectangular numeric inputs, dimensions, and finite softmax values are checked | In Progress | Tensor runtime | Unspecified | Core operations covered; broader invalid-shape testing remains incomplete |
| N-dimensional arrays | Chỉ tensor 2D hiện thấy | Planned | Tensor redesign | Phase 5 | Roadmap |
| Data processing | Chỉ phép toán tensor nhỏ; không có data frame/pipeline tổng quát | Proposed | Tensor/stdlib | Chưa xác định | Không thấy API tương ứng |
| Portable numeric backends | Chưa có backend CPU đa nền tảng hoàn chỉnh | Proposed | Runtime, build system | Chưa xác định | Cần triển khai và đo kiểm trên nhiều nền tảng |

## 6. Web và Application Development (Supporting Features)

| Tính năng | Trạng thái | Ghi chú / bằng chứng |
|---|---|---|
| Backend programming | In Progress | Có interpreter, filesystem và HTTP server một-request; thiếu framework/router, TLS/auth và database |
| Frontend integration | Proposed | Không có JavaScript bridge, browser runtime hay frontend toolchain |
| Web applications | Proposed | Không có full-stack framework; HTTP primitives không đủ để khẳng định hỗ trợ web app hoàn chỉnh |
| Desktop applications / GUI | Proposed | Không thấy GUI toolkit hoặc desktop packaging |
| Mobile apps | Planned | Android/iOS được nêu trong roadmap Phase 7, chưa có toolchain |
| Database integration | Proposed | Không thấy driver hoặc database module |
| GUI tools / desktop UI | Proposed | Không có GUI toolkit hoặc UI designer; desktop applications cũng chưa có packaging/toolkit |
| Authentication | Planned | Chỉ có ý tưởng middleware ở roadmap; chưa có triển khai |
| File processing | In Progress | `fs.read`, `fs.write`, `fs.exists`; test lịch sử read/write. Không thấy JSON/CSV/archive APIs tổng quát |
| Image creation | In Progress | `color` RGB/hex/blend; `image` raster RGB drawing/composition và PPM output interpreter-only; chưa có test report cho additions |
| Image composition | In Progress | Crop vùng ảnh, resize nearest-neighbor và blit có clipping; interpreter-only. Source/docs/example mới, chưa được test. |
| PPM/PNG/JPEG | PPM save có mã; PNG/JPEG read/write chưa triển khai. PPM In Progress; codecs Planned; interpreter-only. | `examples/shape_gallery.pnh`, `KNOWN_ISSUES.md`; chưa xác nhận render trong catalog |
| Application security | Proposed | Chưa có framework/security review hoặc security API tổng quát |

## 7. GPU và High Performance Computing (Advanced Features)

| Tính năng | Trạng thái | Ghi chú |
|---|---|---|
| GPU programming | Planned | Chưa có PNH GPU API/backend |
| CUDA | Planned | Roadmap Phase 5; không có integration code |
| ROCm | Planned | Roadmap Phase 5; không có integration code |
| Portable GPU backend (Vulkan/khác) | Planned | Vulkan được nêu ở roadmap; chưa triển khai |
| CPU numeric kernels | In Progress | machine.vector_add, vector_mul, and dot use AVX2 kernels when available, with scalar fallback; tests cover correctness but there is no benchmark |
| CPU optimization | In Progress | `machine.parallel_sum` chạy tuần tự đến 16.384 phần tử, giới hạn số worker theo kích thước chunk và chỉ kiểm tra/chuyển kiểu một lần; benchmark vi mô ngắn không đảm bảo tốc độ chung; `fast def` chưa có optimizer |
| SIMD | In Progress | AVX2 intrinsics với runtime feature detection cho x86 GCC/Clang; nền tảng/compiler khác dùng scalar fallback; có test backend và vector tail trên host hiện tại |
| Parallel computing / parallel algorithms | In Progress | `machine.parallel_sum(values, workers=0)` dùng tuần tự đến 16.384 phần tử và `std::jthread` với số worker có giới hạn theo lượng dữ liệu; có benchmark vi mô, chưa có scheduler tổng quát |
| Memory optimization | Planned | Hybrid memory manager/arena ở roadmap; `region` hiện chỉ là scope |
| Performance superiority | Proposed goal, unverified | Không có benchmark tương đương C++/Python/Rust; README phủ nhận tuyên bố tốc độ hơn các ngôn ngữ đó |

## 8. Cloud và Distributed Systems (Advanced Features)

| Tính năng | Trạng thái | Ghi chú |
|---|---|---|
| Cloud applications | Planned | Roadmap Phase 7; chưa có cloud SDK/deployment integration |
| Distributed computing / data processing | Planned | Chưa có runtime hay API |
| Microservices | Proposed | Chưa có service framework; HTTP API đơn giản không đồng nghĩa microservices support |
| Service communication | Planned | Phụ thuộc networking an toàn/đầy đủ |
| Load balancing | Proposed | Không thấy triển khai hoặc mục roadmap chi tiết |
| Containers | Planned | Container integration trong roadmap Phase 7 |
| Deployment tooling | Planned | Chưa có deployment tooling; release/installer còn roadmap |

## 9. Security

| Tính năng | Trạng thái | Ghi chú |
|---|---|---|
| Bounds/input validation | In Progress | Một số module kiểm tra kích thước, tọa độ và input; chưa có kiểm toán toàn diện |
| Type safety | In Progress | Static checks cơ bản; có `any` và dynamic values; không có bảo đảm memory/type safety toàn diện |
| Memory safety | In Progress | Runtime values dựa trên C++ smart pointers và managed pointer handle; không có borrow checker/ownership proof; raw addresses không được expose bởi `memory` API hiện tại |
| Secure networking / TLS | Planned | Chưa có TLS hoặc certificate validation |
| Encryption integration | Proposed | Không có crypto API xác nhận |
| Authentication / authorization | Planned | Roadmap networking; chưa triển khai |
| Secure runtime | Planned | Chưa có threat model, sandbox hay security review hoàn chỉnh |
| Dependency security | Proposed | Không có package/dependency manager nên chưa có auditing pipeline |

## 10. Tích hợp với ngôn ngữ khác

| Ngôn ngữ / cơ chế | Trạng thái | Bằng chứng / phân biệt |
|---|---|---|
| C | Proposed | C++ implementation/runtime nội bộ không phải C FFI dành cho PNH user |
| C++ | Proposed | Toolchain được viết bằng C++20; không thấy PNH `extern`/binding API |
| Python | Planned | Python/PyTorch bridge trong roadmap Phase 5; chưa triển khai; Python host environment nêu hạn chế trong `KNOWN_ISSUES.md` |
| JavaScript / Node.js | Proposed | Có mục tiêu kiến trúc FFI nhưng không có bridge trong source/roadmap cụ thể |
| Java | Proposed | Không có JVM/Java bridge |
| PHP | Proposed | Không có PHP bridge |
| C ABI / C++ ABI / FFI | Planned (mục tiêu kiến trúc) | `ARCHITECTURE.md` có ý tưởng FFI; roadmap self-hosting yêu cầu host ABI; chưa thấy API/code hoạt động |
| Runtime/API integration | In Progress, giới hạn | PNH gọi native modules dựng trong executable (`fs`, `machine`, `tensor`, `web`, `memory`, `color`, `image`); đây không phải general-purpose foreign language bridge |

## 11. Thư viện, hệ sinh thái và công cụ (Ecosystem Features)

| Thành phần | Trạng thái | Bằng chứng / ghi chú |
|---|---|---|
| Built-in/host modules | In Progress | Registry có 30 module phân biệt (kèm alias `net.http` cho `web`); 19 module tiện ích mới có API nhỏ, hiện chỉ chạy qua interpreter và chưa có VM parity |
| Remaining standard library (`io`, `sys`, `json`) | Planned | Các module này chưa được đăng ký trong runtime |
| Community libraries | Proposed | Không có package registry/library ecosystem xác nhận |
| Package manager / dependency management | Planned | `pnh pkg` trong roadmap Phase 6; CLI hiện không có command này |
| CLI `run`, `build`, `check`, `repl`, `--help`, `--version` | Implemented (phạm vi cơ bản) | `src/cli/main.cpp`; test report/build docs |
| CLI `test`, `fmt` | Planned | Roadmap Phase 6; CLI không expose lệnh này |
| Build system | Implemented (Windows workflow) | `build.ps1` gọi `g++` C++20 và link `ws2_32`; không phải cross-platform build system hoàn chỉnh |
| Native automated test harness | Implemented (phạm vi cơ bản) | `tests/test_main.cpp`; report lịch sử ghi 13/13 test, không xác nhận thay đổi phát sinh sau snapshot |
| PNH-level test framework | Planned | `pnh test` chưa có |
| Debugger | Planned | Roadmap Phase 6; không có source/debug command |
| Formatter | Planned | Roadmap Phase 6 |
| Documentation generator / website | Planned | Website trong roadmap Phase 8; generator chưa thấy |
| VS Code extension | Planned | Roadmap Phase 6 |
| PNH IDE | Proposed | Chưa có repo/code hay mốc cụ thể; ý tưởng tương lai |
| Installer / release packaging | Planned | Roadmap Phase 8 |
| License | Chưa có | README nêu chưa có license file; quyền tái sử dụng/phân phối chưa được xác định bởi repo |

## 12. Nền tảng hỗ trợ

| Nền tảng | Trạng thái | Bằng chứng / giới hạn |
|---|---|---|
| Windows | Implemented (toolchain hiện tại) | Build script PowerShell, g++ và Winsock2; `TEST_REPORT.md` ghi Windows/MSYS2 g++ run |
| Linux | Proposed / chưa xác nhận | Có nhánh runtime trả OS name, nhưng build/test/conformance không được chứng minh; networking fallback |
| macOS | Proposed / chưa xác nhận | Có nhánh nhận diện OS, nhưng không có build/test evidence hoặc support matrix |
| Android | Planned | Roadmap Phase 7; chưa có toolchain |
| iOS | Planned | Roadmap Phase 7; chưa có toolchain |
| WebAssembly | Planned | Roadmap Phase 7; chưa có backend/toolchain |
| Embedded systems | Planned | Roadmap Phase 7; chưa có target/runtime |

Không suy ra platform được hỗ trợ chỉ từ nhánh `#ifdef` hoặc hàm nhận diện hệ điều hành. Support chính thức cần build và test conformance trên platform đó.

## 13. Tính năng cốt lõi có thể dùng để thử nghiệm hiện nay

1. Viết chương trình PNH nhỏ với biến, kiểu cơ bản, điều kiện, loops, hàm, list và map trên VM với `examples/maps_vm.pnh`.
2. Xử lý lỗi runtime đơn giản bằng `try/catch`.
3. Chạy source qua interpreter hoặc biên dịch bytecode cơ bản sang `.pnhc` rồi chạy bằng PNH VM.
4. Thử `fs`, thông tin máy, tensor 2D, và một số HTTP APIs với các giới hạn đã nêu.
5. Tạo, cắt, resize và ghép ảnh RGB qua interpreter, rồi lưu PPM; đây là prototype chưa nằm trong test report lịch sử.

Các nội dung này phù hợp học tập/thử nghiệm ngôn ngữ. Chưa đủ căn cứ để xem PNH là nền tảng production cho backend/network security, GPU, mobile, cloud hoặc ứng dụng hiệu năng cao.

## 14. Những phần chưa triển khai hoặc cần nghiên cứu

### Planned trong roadmap

- Hoàn thiện standard library; ownership/lifetime, ARC/arena có semantics thật.
- Multithreading, async scheduler, socket TCP/UDP, HTTP/HTTPS, TLS, WebSocket và REST router.
- Traits, inheritance, generics, closures và higher-order functions.
- Tensor N-D, data processing utilities và GPU backend.
- Image codecs/VM support; package manager, `pnh test`, formatter, debugger, VS Code extension.
- Cloud/container, distributed systems, WebAssembly/mobile/embedded.
- Self-hosted compiler/VM, reproducible build; benchmark có thể so sánh và kiểm tra bảo mật. Bytecode hiện có format v2 và còn cần ABI/compatibility policy ổn định.

### Cần nghiên cứu / chưa xác định

- Thiết kế ổn định cho ABI/FFI, package format và version compatibility.
- Memory safety, threat model, TLS/certificate validation, sandboxing, dependency audit.
- Hành vi chuẩn của async/cancellation, exceptions xuyên VM/native boundaries.
- Semantics cho `trait`, `match`, generics, map, class inheritance và module import ngoài built-ins.
- Map trong VM hiện chuẩn hóa mọi khóa qua `to_string()` giống interpreter; thiết kế kiểu khóa và báo lỗi thống nhất giữa các runtime vẫn cần đặc tả.
- Hệ thống build/test đa nền tảng và bằng chứng Windows/Linux/macOS.
- Profiling, optimizer/JIT và benchmark tái lập so với C++/Python/Rust.

## 15. Căn cứ kiểm kê

- `TEST_REPORT.md`: báo cáo lịch sử ngày 2026-12-09, 13/13 unit/integration checks và super demo; tài liệu chính nó xác nhận nhiều thay đổi mới không nằm trong phạm vi report.
- `tests/test_main.cpp`: test case hiện có cho variables/arithmetic, const/type diagnostics, recursion, one-line function, range/interpolation, list/struct, try/catch, while/break/continue, bytecode round-trip, machine/region/fast-def, tensor matmul/ReLU, filesystem.
- Mã nguồn: `src/lexer/`, `src/parser/`, `src/sema/`, `src/interp/`, `src/vm/`, `src/runtime/`, `src/cli/`.
- Tài liệu dự án: `README.md`, `PROJECT_STATUS.md`, `KNOWN_ISSUES.md`, `ARCHITECTURE.md`, `ROADMAP.md`, `docs/SYNTAX_PROPOSAL.md`, `docs/SELF_HOSTING.md`, `docs/GETTING_STARTED.md`.
- Ví dụ là bằng chứng về cách viết dự kiến, không tự nó xác nhận compile/test thành công.

**Giới hạn xác minh:** danh mục được tạo bằng cách đọc source và báo cáo hiện có; không chạy build, test suite, benchmark, network request hoặc ví dụ đồ họa trong lúc lập tài liệu. Các trạng thái `In Progress` cần được nâng lên `Implemented` sau khi có test tự động phù hợp và cập nhật report. Các API crop/resize/blit được thêm sau lần kiểm kê này và chưa được xác minh bằng build hoặc test.

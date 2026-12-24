# Kiểm chứng đường thay chữ

## Phạm vi và môi trường

Ngày 24 tháng 12 năm 2026, Ubuntu 26.04.1 amd64, GCC 15.2, glibc, libdbus 1.16.2. Nhánh `feature/key-delivery-auto-mode` xuất phát từ `eb1f53b`. Không có nhánh `dev` trong bản sao này.

**Chưa đủ điều kiện phát hành.** Bộ CTest đầy đủ đã chạy được và đạt. Chưa thử trên phiên desktop, màn hình và thiết bị uinput thật, chưa thử nâng cấp gói, chưa chạy musl. Không sử dụng cấu hình và phiên D-Bus thật của người dùng.

Phần A4 và B3 bên dưới ghi lại lượt đầu trong ngày, khi máy chưa có CMake, Fcitx5 và Qt6 bản phát triển. Kết quả mới nằm ở mục tiếp theo.

## Chạy lại với bộ CTest đầy đủ

Công cụ và thư viện phát triển được đặt trong thư mục tạm, chạy trong hộp cát không có mạng. Mã được thử là các commit từ `2e4c8ea` đến `ca5ced7`, xây trên `232e4f1`.

| Phạm vi | Kết quả |
|---|---|
| CTest với GCC 15 | **80/80 đạt** trong 16,88 giây, gồm 13 bài mới |
| Bản ghép thử với `feature/settings-bilingual-macros`, Clang 21, ASan và UBSan | **90/90 đạt**, `detect_leaks=0` |
| Định dạng và phân tích tĩnh | `clang-format` đạt. `clang-tidy` 21 không báo gì mới trên 54 tệp `.cpp` đã đổi của bản ghép thử, còn vài cảnh báo có sẵn từ `main` |

### Lỗi đã sửa trong lượt này

- `LotusDelayedTaskRunner::workerLoop` chờ theo thời hạn của một phần tử có thể đã bị xóa. Nay sao chép thời hạn trước.
- Bàn phím ảo Wayland trả về cùng một kết quả cho hai trường hợp chưa gửi và đã gửi một phần, nên addon có thể xóa chữ hai lần. Nay trả về `DeliveryResult` và chỉ đổi đường gửi khi chắc chắn chưa có phím nào đi.
- Ở chế độ Smooth, khi AppHook từ chối, đường dự phòng gõ thêm một ký tự neo. Nay chỉ gõ neo một lần.
- Phím gõ trong lúc chờ AppHook nằm lại trong hàng đợi nếu đường dự phòng không có phản hồi. Nay được phát lại ngay.
- Khôi phục dòng nhật ký khi không kết nối được máy chủ uinput mà `log_privacy` yêu cầu.
- `dbus_deferred_commit` dùng lại vòng lặp sự kiện đã thoát và dừng đột ngột. Đã đổi thứ tự các bước, giữ nguyên phép kiểm tra.
- `runtime_safety` thất bại khi có D-Bus của phiên làm việc. Bài kiểm thử nay tự tách khỏi D-Bus đó.

`wayland_delivery` tái hiện ba lỗi gửi phím bằng một máy chủ Wayland riêng và một AppHook giả. Bỏ từng bản sửa ra thì bài này thất bại đúng bước tương ứng.

## A4

Dùng GCC biên dịch các hàm xử lý phím, phát yêu cầu, nhận phản hồi và hết hạn của LotusState từ từng SHA trong thư mục build riêng. Dùng KeyProcessor thật với Telex, cặp socket UNIX dạng SEQPACKET, bộ gửi thử dùng write/read, đối tượng ô nhập và vòng lặp sự kiện mô phỏng. Đồng hồ thử được đẩy qua hạn 600 ms. Trước khi sửa, chạy riêng sendKbMsg và finishOverdueReplacement trên mã gốc. Thử lại cả đường xử lý phím sau khi sửa. Không coi việc ghi thành công vào cặp socket là xác nhận widget đã sửa văn bản.

Tập thử nhập một từ ba ký tự rồi gõ phím thêm dấu. Giữa chuỗi xóa, ô nhập đã nhận một phím xóa chữ thật, cộng một phím xóa neo nếu là Smooth. Mỗi ca có biến thể ngừng gõ sau một phím tiếp theo và chuyển sang ô khác. Khi chưa xóa đủ, phục hồi đuôi gốc có phản hồi, giữ phím tạo dấu ở dạng thô và giữ phím đệm. Khi đã xóa đủ, chỉ chốt một lần. Khi đổi đích, hủy yêu cầu và không chuyển dữ liệu đệm.

| Chế độ | Điểm ngắt | 7.1.1 khi ngừng gõ | 067b1d6 khi ngừng gõ | 067b1d6 đổi ô |
|---|---|---|---|---|
| Smooth | Trước khi gửi | Chờ, chèn trùng khi có sự kiện | Đạt | Đạt |
| Smooth | Giữa chuỗi | Chờ, chèn trùng khi có sự kiện | Đạt | Đạt |
| Smooth | Trước Pause | Chờ đến sự kiện tiếp theo | Đạt | Đạt |
| SuperSmooth | Trước khi gửi | Chờ, chèn trùng khi có sự kiện | Đạt | Đạt |
| SuperSmooth | Giữa chuỗi | Chờ, chèn trùng khi có sự kiện | Đạt | Đạt |
| SuperSmooth | Trước Pause | Chờ đến sự kiện tiếp theo | Đạt | Đạt |

Không lặp yêu cầu xóa trong 12 ca. Cùng kết quả tại `ad0046c`. Kiểm thử cũ `focus_out_mid_replacement` đòi chèn cả từ dù mới thấy một trong ba phím xóa. Đã thay bằng đối chiếu văn bản cuối bao gồm tiền tố còn lại. Đã sửa tên tùy chọn CMake `USES_KB_SOCKET` của `focus_out_no_uinput_clears` để dùng đúng không gian tên riêng.

Cần thử thêm khi ứng dụng nuốt phím, xóa vùng chọn hoặc không chuyển phản hồi về addon. Số phím đã chuyển tiếp không đảm bảo số ký tự widget đã xóa. Khi đã gửi neo Smooth nhưng chưa hề nhận phản hồi, không tự xóa neo vì có thể xóa nhầm chữ.

## B3

### Đo mô phỏng trên cùng máy

GCC với `-O2` cho mã điều phối và cùng một bản lõi `-O1`. Ba lượt cho mỗi SHA và chế độ, mỗi lượt 1.000 yêu cầu. Tính từ phím gây thay chữ đến khi xử lý xong phản hồi Pause bằng đồng hồ monotonic, lấy mẫu thứ 500 và 950 theo thứ tự tăng dần. Cùng bộ mô phỏng như A4, không ngủ giữa các phản hồi. Đơn vị trong bảng là nano giây. Kết quả chỉ mô tả chi phí xử lý trên máy thử, chưa đo độ trễ gõ trên desktop.

| SHA | Chế độ | Trung vị từng lượt | p95 từng lượt | Sai văn bản / số lần |
|---|---|---|---|---|
| eb1f53b | Smooth | 10443, 10391, 10376 | 10641, 10596, 10594 | 0 / 3000 |
| eb1f53b | SuperSmooth | 10343, 10379, 10373 | 10430, 10605, 10622 | 0 / 3000 |
| 067b1d6 | Smooth | 10869, 10941, 10923 | 11362, 11036, 11007 | 0 / 3000 |
| 067b1d6 | SuperSmooth | 10822, 10765, 10803 | 11143, 10937, 11930 | 0 / 3000 |
| ad0046c | Smooth | 11000, 11038, 11038 | 11104, 11157, 12751 | 0 / 3000 |
| ad0046c | SuperSmooth | 10945, 10899, 10944 | 11157, 11018, 11089 | 0 / 3000 |

Mỗi lượt phát đúng 1.000 yêu cầu. Tại `ad0046c`, mỗi lượt có 1.000 phản hồi, không hết hạn, không tràn và không bỏ phím. Không ghi nhận lỗi mất, lặp hoặc sai dấu trong 18.000 lần thay chữ. Tập đo dùng một ô, tình huống đổi ô nằm riêng ở A4. Mức dao động và thiếu hai nhóm ứng dụng thật khiến dữ liệu này chưa đủ để thay đổi độ trễ mặc định.

### `delivery_benchmark` với Fcitx5 thật

Chạy trên máy rảnh, bản dựng Debug với GCC, máy chủ phím mô phỏng, ba lượt cho mỗi cấu hình, mỗi lượt 1.000 lần thay chữ. Cột `StudyPostDelay` cho biết có bật chế độ so sánh độ trễ hay không. Đơn vị là micro giây.

| Chế độ | `StudyPostDelay` | Trung vị từng lượt | p95 từng lượt | Sai văn bản |
|---|---|---|---|---|
| SuperSmooth | tắt | 103,0 · 102,9 · 102,9 | 113,6 · 109,6 · 109,5 | 0 / 3000 |
| Smooth | tắt | 106,0 · 106,1 · 106,3 | 113,6 · 112,6 · 113,3 | 0 / 3000 |
| SuperSmooth | bật | 103,4 · 103,3 · 103,2 | 110,6 · 110,2 · 110,3 | 0 / 3000 |
| Smooth | bật | 106,4 · 106,7 · 106,7 | 113,2 · 113,8 · 113,6 | 0 / 3000 |

Số này không so trực tiếp được với bảng trên vì khác bộ mô phỏng và mức tối ưu. Nó cũng không phải độ trễ người dùng cảm nhận trên desktop.

### Kiểm tra số đếm

Kiểm thử `delivery_diagnostics` dùng 106 yêu cầu tổng hợp, gồm 100 được xác nhận, một chỉ gửi, hai hết hạn, một chưa rõ kết quả, một bị từ chối và một bị hủy. Bốn lần đổi đường gửi, ba phím bỏ, một lần tràn, mức đầy cao nhất 50. Thời gian thiếu phản hồi không vào trung vị và p95. Biểu đồ tần suất dùng cận trên của khoảng, sai số dưới 0,8% cho các mẫu từ 256 µs. Xóa thống kê vô hiệu hóa cả các phản hồi đang chờ.

`runtime_status` kiểm tra thông điệp libdbus cho trạng thái kiểu `a{sv}`, bản xem trước JSON v1 và thao tác xóa. Đã kiểm tra thao tác QML bằng JavaScript với client giả. Phần hiển thị cần client của Agent 2 tại `ca3d1f0`, mới ghép thử trong thư mục tạm. Khi thiếu API, giao diện báo chưa có thống kê.

### Chạy lại khi đủ phụ thuộc

Chạy từ gốc worktree Agent 1. Các kiểm thử giao tiếp với addon cần cả thư viện phát triển và quyền tạo socket. Bài nào cần D-Bus thì tự mở phiên riêng, nên không cần bọc `ctest` trong `dbus-run-session`.

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DBUILD_UINPUT=ON -DBUILD_QML_SETTING=ON
cmake --build build --parallel 4
ctest --test-dir build -N
ctest --test-dir build --output-on-failure --no-tests=error
ctest --test-dir build -V -R '^delivery_benchmark$'
python3 packaging/check-versions.py --tag v7.1.1 --nix
```

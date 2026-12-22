# Bộ mẫu song ngữ

Dùng `development.tsv` để điều chỉnh luật và giữ riêng `evaluation.tsv` để đánh giá. Hai tệp chứa các câu mẫu do dự án tự kiểm tra với từ điển đi kèm. Chạy từ thư mục gốc sau khi build với `BUILD_TESTING=ON`.

```sh
ctest --test-dir build -L bilingual --output-on-failure
```

Mỗi dòng có năm cột phân cách bằng tab. Lần lượt là nhóm, bật tự khôi phục (`yes` hoặc `no`), chuỗi phím Telex, chuỗi phím VNI và kết quả chung. Trình kiểm thử thêm một dấu cách để chốt từ cuối, đối chiếu cả phần đã chốt và phím được chuyển tiếp.

Mỗi nhóm có câu giữ nguyên và câu có phần tiếng Việt cần biến đổi. Với URL, đường dẫn và mã nguồn, kiểm tra cả văn bản tiếng Việt đứng cạnh phần cần giữ nguyên. Các mẫu mô tả hành vi hiện tại của KeyProcessor. Bộ dữ liệu chuẩn trong `test/golden/` được giữ riêng.

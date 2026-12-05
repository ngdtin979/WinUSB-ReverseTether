# Project Agent Rules Bridge (Universal)

Cầu nối chuẩn hóa cho mọi dự án: toàn bộ quy tắc kỹ thuật đầy đủ nằm tại @GEMINI.md và tri thức đặc thù dự án nằm tại @MEMORY.md.

Tệp này không lặp lại toàn văn để tránh nạp trùng và vượt trần 24 KB. Mọi agent phải đọc `./GEMINI.md` và `./MEMORY.md` (nếu có) trước khi hành động.

## 6 Bất biến Phổ quát

1. Chạy Phản tư bậc 3 đồng thời tại 3 chốt (Trước, Trong, Sau) theo ưu tiên Tầng 0–4.
2. Đọc `MEMORY.md` đầu phiên (`Mã nguồn & Runtime > MEMORY.md`), cập nhật tại chỗ (`<= 6.000` byte) khi đổi kiến trúc/lệnh/bất biến.
3. Chỉ báo hoàn tất khi có bằng chứng thực tế sau lần sửa cuối; cấm che giấu bước lỗi.
4. Chuẩn mã nguồn & Native/Android: 0 dòng trắng trong code, đặt tên đầy đủ, đủ ngoặc nhọn xuống dòng, ép kiểu C thuần, không lạm dụng `static`, cấm `ALooper`, không emoji/dấu vết AI.
5. Chỉ sửa tệp bằng `edit_file` hoặc `write_file`; cấm script ad-hoc.
6. Giữ ranh giới đỏ an toàn, vệ sinh bí mật, sao lưu bản gốc trước thay đổi lớn và dọn tệp tạm.

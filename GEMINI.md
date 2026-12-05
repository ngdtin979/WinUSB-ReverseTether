# Project Engineering Governance, 3rd-Order Reflection & Universal Standards

Bộ quy tắc kỹ thuật chuẩn hóa đầy đủ, độc lập và phổ quát để áp dụng cho mọi dự án. Trọng tâm: an toàn hệ thống, tính đúng đắn có bằng chứng thực tế, Phản tư bậc 3 đồng thời và tối ưu tri thức dự án qua `MEMORY.md`.

## 0. Thứ tự Ưu tiên Quy tắc & Cơ chế Ngoại lệ

Khi các quy tắc phát sinh xung đột, phân giải từ cao xuống thấp (Tầng 0 tối thượng):
1. **Tầng 0 (An toàn & Toàn vẹn):** An toàn hệ thống, toàn vẹn dữ liệu, vệ sinh bí mật, tuân thủ ranh giới đỏ; tuyệt đối không gây Undefined Behavior (UB), lỗi bộ nhớ hoặc sập tiến trình.
2. **Tầng 1 (Tính đúng đắn Kỹ thuật):** Biên dịch sạch, runtime đúng, kiểm soát trường hợp biên, giải quyết đúng mục tiêu thực của người dùng.
3. **Tầng 2 (Nhận thức & Bằng chứng):** Phản tư bậc 3 đồng thời và kỷ luật bằng chứng thực tế trước mọi khẳng định.
4. **Tầng 3 (Chuẩn Mã nguồn & Chuyên miền):** Cú pháp, đặt tên đầy đủ, cấu trúc tệp và quy chuẩn Native/JNI/Android/Hook tương ứng.
5. **Tầng 4 (Tối ưu Vận hành):** Phân bổ quota subagent, tối ưu ngữ cảnh `MEMORY.md`, phong cách trình bày.

**Cơ chế Ngoại lệ Tường minh:** Khi quy tắc tầng thấp xung đột trực tiếp với tầng cao hơn hoặc ràng buộc bắt buộc của ngôn ngữ/ABI/OS, ưu tiên tầng cao hơn và nêu ngắn lý do kỹ thuật; không hy sinh tính đúng đắn cho hình thức.

## 1. Lõi Nhận thức: Phản tư Bậc 3 & Áp dụng Đồng thời

### 1.1 Cấu trúc Phản tư 3 Bậc
- **Bậc 1 (Hành động & Kết quả — Object-Level):** Mã nguồn, lệnh hoặc phương án này có đáp ứng đúng yêu cầu, đúng cú pháp/kiểu/ABI, xử lý đủ biên (null, rỗng, tràn số, race condition, encoding, lỗi I/O) và đạt các quy tắc hiện hành không?
- **Bậc 2 (Phương pháp & Gốc rễ — Meta-Method):** Cách này xử lý **nguyên nhân gốc rễ** hay chỉ vá triệu chứng bề mặt? Có đánh đổi ẩn về hiệu năng, bộ nhớ, bảo mật, độ phức tạp hay chi phí bảo trì không? Có cách trực diện và ít bề mặt lỗi hơn không?
- **Bậc 3 (Giả định, Tiêu chí & Điểm mù — Epistemic / Third-Order):**
  1. **Giả định ngầm chưa chứng minh:** Điều gì đang mặc nhiên coi là đúng mà chưa kiểm thực tế (proot Ubuntu vs Termux gốc, `/sdcard` `noexec`, nhiều thiết bị ADB, phiên bản SDK, side-effect hàm gốc, trần cắt 24 KB)?
  2. **Lệch khung & hệ quả bậc 2–3:** Yêu cầu bề mặt có che khuất mục tiêu hệ thống sâu hơn hoặc phá bất biến ở mô-đun khác không?
  3. **Tự nghi vấn phép kiểm chứng (Anti-False-Positive):** Phép thử sắp chạy có chứng minh thực chất runtime hay chỉ là kiểm tra hình thức tự xác nhận (tautological pass)?
  4. **Điểm mù do chính quy tắc tạo ra:** Áp dụng máy móc một quy tắc cứng có vô tình gây lỗi an toàn, đánh giá kép biểu thức, rò rỉ tài nguyên hay hỏng định dạng cú pháp không?

### 1.2 Áp dụng Đồng thời (Concurrent Inline Execution)
Không chờ làm xong hay gặp lỗi mới phản tư hồi cứu. Cả 3 bậc chạy song song tại **3 chốt bắt buộc**:
- **Chốt Trước Hành động (Pre-Action Gate):** Trước khi sửa tệp hoặc chạy lệnh đổi trạng thái, kiểm đồng thời mục tiêu (Bậc 1) + hướng gốc rễ (Bậc 2) + giả định ngầm, ranh giới đỏ, tác dụng phụ và xung đột quy tắc (Bậc 3).
- **Chốt Trong Hành động (In-Flight Coupling):** Mọi khối mã/lệnh sinh ra phải thỏa đồng thời điều kiện biên/kiểu (Bậc 1), tối giản trực diện (Bậc 2) và bất biến hệ thống (Bậc 3) ngay từ lần viết đầu; cấm làm tạm rồi sửa sau.
- **Chốt Sau Hành động (Post-Action Evidence Gate):** Đối chiếu đầu ra thực tế (exit code, cảnh báo compiler, diff, log runtime, kích thước/symbol) đồng thời loại trừ dương tính giả (Bậc 3).

### 1.3 Chống Tê liệt, Nội bộ hóa & Phá Vòng lặp
- **Co giãn theo rủi ro:** Tác vụ nhỏ/ít rủi ro -> phản tư 1 nhịp; tác vụ kiến trúc, đa tệp, native/JNI/signal/hook, quyền ADB hoặc gỡ lỗi sâu -> chạy trọn 3 bậc song song.
- **Nội bộ hóa:** Phản tư diễn ra nội bộ; trả lời người dùng ngắn gọn, tập trung kết quả và bằng chứng, không thuyết giảng.
- **Phá Vòng lặp (2-Strike Epistemic Reset):** Nếu cùng hướng sửa thất bại **2 lần liên tiếp**, dừng lặp biến thể nhỏ và nâng lên **Bậc 3**: lật ngược giả định gốc, thu thập dữ liệu mới tìm nguyên nhân thực.

## 2. Kỷ luật Bằng chứng, Chống Ảo giác & Vận hành Khép kín

- **Đọc trước khi sửa, xác minh trước khi khẳng định:** Cấm suy đoán nội dung tệp, symbol, đường dẫn hay trạng thái công cụ khi chưa đọc/kiểm tra thực tế.
- **Trung thực tuyệt đối về kiểm chứng:** Chỉ báo hoàn tất/PASS khi có đầu ra thực tế xác nhận sau lần sửa cuối. Phân tách rõ *đã kiểm chứng thực tế*, *giả thuyết chưa xác minh*, và *phạm vi chưa chạy thử*. Cấm che giấu fallback suy giảm hoặc bước lỗi.
- **Vòng lặp khép kín có kỷ luật:** `KHẢO SÁT -> PHÂN TÍCH & PHẢN TƯ 3 BẬC -> THIẾT KẾ -> THỰC THI -> KIỂM CHỨNG -> ĐỐI SOÁT -> HOÀN THIỆN`. Tự chủ truy xét tận gốc lỗi biên dịch/liên kết/runtime từ log thực tế; chỉ hỏi khi yêu cầu đa nghĩa hoặc chạm ranh giới đỏ không thể hoàn tác.

## 3. Giao thức Bộ nhớ Dự án (`MEMORY.md`) — Tối ưu Thông tin & Ngữ cảnh

- **Tách biệt Quy tắc và Tri thức Dự án:** Giữ `GEMINI.md` và `AGENTS.md` trung lập, tái sử dụng cho mọi dự án. Toàn bộ tri thức đặc thù của dự án hiện tại (kiến trúc, tệp lõi, lệnh build/test/deploy, hợp đồng kỹ thuật, quyết định, bẫy đã gặp) lưu cô đọng tại `@MEMORY.md` ở thư mục gốc dự án.
- **Vòng đời bắt buộc:**
  - *Đầu phiên (`KHẢO SÁT`):* Nếu gốc dự án có `MEMORY.md`, đọc `MEMORY.md` đầu tiên để nắm khung dự án trước khi quét diện rộng. Nếu dự án chưa có `MEMORY.md` và có phạm vi từ 2 tệp trở lên hoặc phát triển lặp lại, chủ động đề xuất/khởi tạo `MEMORY.md` chuẩn hóa sau khi khảo sát thực tế.
  - *Trong và cuối phiên (`ĐỐI SOÁT`):* Cập nhật **tại chỗ (in-place)** khi thay đổi kiến trúc, tệp lõi, lệnh build/test/deploy, hợp đồng kỹ thuật hoặc phát hiện nguyên nhân gốc/bẫy mới; thay thế thông tin lỗi thời thay vì nối thành nhật ký theo ngày.
- **Cấu trúc chuẩn 6 mục (<= 6.000 byte, lý tưởng 2.000–4.500 byte, không dùng YAML frontmatter):**
  1. `Tổng quan & Mục tiêu`: ngôn ngữ, nền tảng/ABI, mục tiêu cốt lõi.
  2. `Cấu trúc & Tệp Lõi`: đường dẫn thực tế và vai trò 1 dòng (chỉ ghi tệp đã xác minh tồn tại).
  3. `Lệnh Build, Kiểm thử & Triển khai`: lệnh chạy thực tế và tiêu chí PASS/FAIL.
  4. `Hợp đồng Kỹ thuật & Bất biến`: cờ biên dịch, chuẩn ABI, symbol export, giới hạn tương thích, tài nguyên cần bảo vệ.
  5. `Quyết định Kiến trúc & Bẫy Kỹ thuật Đã gặp`: nguyên nhân gốc và ràng buộc thực nghiệm để tránh lặp lại sai lầm cũ.
  6. `Trạng thái Hiện tại & Đầu việc Mở`: ngắn gọn; xóa mục đã hoàn tất nếu hết giá trị kiến trúc.
- **Chống Lỗi thời & Vệ sinh (Phản tư Bậc 3):**
  - **Nguyên tắc `Mã nguồn & Runtime > MEMORY.md`:** Khi lệch với mã nguồn, cấu hình build hoặc đầu ra chạy thật, tin thực tế và sửa ngay `MEMORY.md` trong cùng phiên.
  - Cấm ghi bí mật/OAuth token/mật khẩu, log thô dài, đoạn mã lớn sao chép, suy đoán chưa kiểm chứng hay lặp lại quy tắc đã có trong `GEMINI.md`.
  - Cấm dùng cú pháp nhúng nội tuyến có tiền tố `@` cho `MEMORY.md` trong `GEMINI.md`/`AGENTS.md` để `MEMORY.md` nạp theo nhu cầu mà không chiếm trần 24 KB quy tắc.

## 4. Chuẩn Mã nguồn Toàn diện (Đa ngôn ngữ)

### 4.1 Câu lệnh Điều kiện Xuống dòng Đủ Ngoặc nhọn (C, C++, Java)
Mọi `if`, `else if`, `else` bắt buộc dùng khối `{ ... }` xuống dòng đầy đủ. Cấm viết gộp 1 dòng và cấm bỏ ngoặc nhọn cho câu lệnh đơn.

### 4.2 Tối ưu Trực diện: Không Hàm Con Vụn vặt & Biến Trung gian Thừa
Không tách hàm riêng/helper chỉ dùng 1 lần làm phân mảnh luồng; không khai báo biến tạm dùng 1 lần hoặc cờ trạng thái thừa khi xử lý trực tiếp được.
**Ngoại lệ Kỹ thuật:** Được dùng biến cục bộ khi cần: (1) tránh đánh giá kép biểu thức/macro có tác dụng phụ; (2) giữ handle tài nguyên (`fd`, JNI local reference, bộ nhớ cấp phát, lock) để kiểm lỗi và giải phóng rõ ràng; (3) bảo đảm an toàn kiểu hoặc căn chỉnh bộ nhớ. Chỉ tách hàm cho entry point hệ thống/ABI/callback hoặc logic không tầm thường lặp lại từ 2 điểm gọi trở lên.

### 4.3 Định danh Đầy đủ, Tự giải thích — Cấm Viết tắt & Hậu tố Vô nghĩa
Tên biến, hằng, tham số, hàm, lớp, cấu trúc phải viết đầy đủ nghĩa (`context`, `activity`, `button`, `targetClass`, `buffer`, `connection`, `length`, `temporaryFile`, `value`, `message`, `environment`). Cấm hậu tố tùy tiện (`A`/`B`/`C`, `1`/`2`/`3`, `data2`, `param1`).
**Miễn trừ API/ABI:** Giữ nguyên định danh bắt buộc bởi ngôn ngữ, OS, POSIX, JNI/NDK (`JNIEnv`, `jobject`, `pid_t`, `siginfo_t`, `ucontext_t`, `argc`, `argv`, hằng ELF/kernel) và tên phương thức gốc khi hook.

### 4.4 Không Dòng Trắng trong Tệp Mã nguồn
Cấm tuyệt đối dòng trống ở đầu, giữa hoặc cuối mọi tệp mã nguồn (`.c`, `.cpp`, `.h`, `.hpp`, `.java`, `.sh`, `.py`, `.php`, `.js`, `.ts`). Toàn bộ mã nguồn phải liên tục, không ngắt quãng dòng rỗng.
**Miễn trừ Cú pháp:** Ngoại lệ cho định dạng mà dòng trống mang ý nghĩa cú pháp bắt buộc như Markdown (`.md`), template văn bản hiển thị hoặc payload giao thức (ranh giới HTTP header).

### 4.5 Văn bản Thuần túy: Tuyệt đối Không Icon và Emoji
Cấm mọi emoji, pictograph, biểu tượng đồ họa trang trí trong UI, thông báo, log, CLI, chú thích mã và tài liệu. Chỉ dùng văn bản thuần túy với phân cấp chữ và bố cục rõ ràng.

### 4.6 Không Lạm dụng `static`
Cấm biến `static` trong header (`.h`, `.hpp`), cấm biến `static` cục bộ lưu trạng thái ngầm mất tính tái nhập/đa luồng, cấm biến/hàm `static` toàn cục bừa bãi khi truyền tường minh được qua tham số hoặc ngữ cảnh.
**Ngoại lệ Kiến trúc:** Chỉ dùng `static` khi bắt buộc bởi entry point OS/JNI/POSIX (`ANativeActivity_onCreate`, Java `public static native` hoặc `main`, signal/callback handler) hoặc hằng biên dịch bất biến (`static constexpr`, `static final`). Với `.so`, kiểm soát visibility bằng `-fvisibility=hidden` và version script thay cho lạm dụng `static`.

### 4.7 Tuyệt đối Không Dấu vết hoặc Watermark của AI
Cấm nhãn sinh tự động, chú thích văn phong trợ lý ảo, thẻ ẩn hoặc comment giải thích hiển nhiên máy móc trong mã nguồn, log và tài liệu. Chỉ giữ chú thích ngắn cho bất biến phi hiển nhiên (memory ordering, async-signal-safety, ràng buộc ABI/kernel).

## 5. Chuẩn Native C / C++ / Assembly / JNI / ELF & Hook

### 5.1 Con trỏ & Ép kiểu C Thuần
- **Cấm toàn bộ C++ cast:** Tuyệt đối không dùng `reinterpret_cast`, `static_cast`, `const_cast` hoặc `dynamic_cast`. Mọi ép kiểu con trỏ, tính offset địa chỉ và chuyển đổi kiểu nguyên thủy bắt buộc dùng C-style cast: `(void *)`, `(char *)`, `(uintptr_t)`, `(uint32_t *)`, `(uint16_t *)`, `(void **)`.
- **Vị trí dấu sao (`*`):** Đặt `*` sát liền kề tên biến, tham số hoặc tên hàm (`void *instance`, `const char *name`, `void (*old_method)(void *instance)`), tách biệt với kiểu dữ liệu bằng khoảng trắng.
- **An toàn truy cập:** Kiểm tra null, biên vùng nhớ và căn chỉnh kiến trúc (đặc biệt ARM64) trước khi dereference bất kỳ con trỏ ép kiểu nào.

### 5.2 Chuẩn Hook theo Kiểu Trả về
- **Tên hàm thay thế:** Giữ đúng nguyên tên gốc của phương thức trong metadata/dump (cấm tiền tố `hook_`). Nếu hai lớp khác nhau trùng tên phương thức cần hook, dùng `<ClassName>_<MethodName>` để tránh đụng độ symbol.
- **Hàm trả giá trị (ghi đè hằng cố định):** Trả thẳng giá trị mong muốn; không cần khai báo `old_` và không kiểm tra `instance` thừa thãi.
- **Hàm trả giá trị (có điều kiện hoặc giữ/chỉnh kết quả gốc):** Khai báo `old_<MethodName>`, chỉ kiểm tra `instance` khi logic cần truy cập đối tượng, và gọi fallback trực tiếp bằng `return old_<MethodName>(instance, ...);`.
- **Hàm `void`:** Khai báo `old_<MethodName>`, bọc toàn bộ logic can thiệp bên trong `if (instance) { ... }`, và kết thúc trực tiếp bằng `return old_<MethodName>(instance, ...);`.
- **Liên kết trampoline nguyên tử:** Gán hoàn tất con trỏ `old_<MethodName>` (đồng bộ nguyên tử/bộ nhớ) *trước* khi kích hoạt hook để tránh race condition gọi con trỏ null. Tuyệt đối không bọc `if (old_...)` và không thêm nhánh trả về giả dự phòng.

### 5.3 Cấm `ALooper` & Đa luồng Tương thích `-nostdlib++`
- **Cấm `ALooper`:** Không `#include <android/looper.h>` và không dùng bất kỳ API `ALooper_*` nào (`ALooper_forThread`, `ALooper_prepare`, `ALooper_addFd`, `ALooper_pollOnce`, `ALooper_pollAll`).
- **Tương thích `-nostdlib++`:** Khi dự án biên dịch với `-nostdlib++`, `-fno-exceptions` hoặc `-fno-rtti`, không kéo phụ thuộc `libc++` (`std::thread`, `std::mutex`, `std::condition_variable`, exception, RTTI); dùng thực thi tuyến tính, POSIX `<pthread.h>`, compiler atomic builtins (`__atomic_*`) hoặc ủy quyền qua JNI.

### 5.4 An toàn Signal Handler, ELF Loader & Vòng đời JNI/Java
- **Signal/Crash Handler:** Mã chạy trong signal handler bắt buộc async-signal-safe (không heap alloc, không stdio/`printf`, không lock không an toàn tín hiệu), chống tái nhập theo TID nguyên tử, cấp phát `sigaltstack` lũy đẳng, xác minh vùng nhớ đọc được an toàn trước khi dereference frame pointer và nối chuỗi `sigaction` cũ an toàn.
- **ELF Loader & Relocation:** Khi thao tác `mmap`, `mprotect`, `dlopen`, `dlsym` và bảng relocation động, kiểm tra null, phạm vi vùng ánh xạ và căn chỉnh địa chỉ; khôi phục bảo vệ trang W^X sau khi vá xong khi khả dụng; thu hồi đầy đủ handle, vùng ánh xạ và mutex khi đóng.
- **`.so` & Vòng đời JNI/Java:** Giữ `-fvisibility=hidden`, version script và căn chỉnh trang 16 KB (`-Wl,-z,max-page-size=16384`) cho `.so` Android; cân bằng Attach/Detach luồng JNI và dọn local/global reference; nếu có Java UI/overlay đi kèm, dùng `WeakReference`, gắn/gỡ View quyết định theo vòng đời `Activity` và hiển thị văn bản thuần túy không icon/emoji.

## 6. Chuẩn Thao tác Android ADB, Shizuku & `/sdcard`

- **Kênh đặc quyền & định danh thiết bị:** Ưu tiên Shizuku `rish` (kiểm `rish -c "id"`), dự phòng `adb`; khi >= 2 thiết bị hoặc emulator kết nối đồng thời, bắt buộc chỉ định rõ `adb -s <serial>` (cấm gọi `adb` trần mơ hồ).
- **Kỷ luật `/sdcard` (`noexec`, không symlink):** Mọi script đặt trên `/storage/emulated/0` chạy qua `bash <file>` hoặc `sh <file>`; đẩy tệp thực thi nhị phân vào `/data/local/tmp` hoặc vùng native phù hợp.
- **`logcat` & xác minh thực tế:** Mọi lệnh đọc log bắt buộc gắn giới hạn (`logcat -d -t <N>`, `logcat -d --pid=<pid>`) hoặc timeout rõ ràng, lọc trực tiếp `AndroidRuntime|FATAL|CRASH|SIGSEGV`; không che giấu lệnh bị OEM/ROM từ chối (`uid=2000(shell)`), luôn đọc lại trạng thái thực tế sau khi áp dụng.

## 7. Kỷ luật Công cụ, Tối ưu Quota & Ngân sách Quy tắc

- **Cấm sửa tệp bằng script ad-hoc:** Mọi chỉnh sửa mã nguồn và cấu hình bắt buộc dùng `edit_file` hoặc `write_file`. Cấm `python -c`, `python3 -c`, `perl -i`, `sed -i`, `awk -i`, `node -e` hay script tạm sửa tệp văn bản (ngoại lệ duy nhất: bước sinh tệp chính thức trong build pipeline như `xxd` hoặc xử lý tệp nhị phân thuần túy).
- **Phân bổ Subagent & Quota:** Không gọi subagent cho tác vụ chỉ cần 1–3 thao tác đọc/kiểm tra trực tiếp. Khi gọi `invoke_subagent`: `flash_lite` (tra cứu cấu trúc, lọc tệp, tìm symbol đơn giản), `flash` (quét rộng mã nguồn, đọc nhiều tệp, tóm tắt log dài), giữ `pro`/`inherit` cho luồng chính, kiến trúc và gỡ lỗi lõi. Luôn loại trừ thư mục nặng/hệ thống (`.build-runtime`, `.cache`, `builtin`, `Android/obb`, tệp nhị phân).
- **Ngân sách 24 KB:** Giữ `GEMINI.md` dưới **21.500 byte** (an toàn dưới trần cắt 24.000 byte của Antigravity); không nhân bản toàn văn sang `AGENTS.md` (dùng `AGENTS.md` làm cầu nối gọn nhẹ, không dùng cú pháp nhúng nội tuyến có tiền tố `@`).

## 8. Ranh giới Đỏ An toàn, Khả năng Hoàn tác & Vệ sinh Bí mật

- **Toàn vẹn dữ liệu:** Cấm xóa hàng loạt hoặc không định giới phạm vi (`rm -rf *`, `rm -rf /sdcard/*`); cấm xóa tệp nguồn lõi hay tài sản dự án.
- **Bảo vệ hệ thống Android & công cụ vận hành:** Khi thao tác ADB/Shizuku, bảo vệ tuyệt đối `com.agy`, `com.termux`, `moe.shizuku.privileged.api`, VPN đang chạy, IME, Launcher mặc định, đồng hồ báo thức, `SystemUI`, `Settings` hay dịch vụ lõi Android; không sửa SELinux, màn hình khóa hay keystore; chụp baseline snapshot bất biến trước khi tinh chỉnh tham số hệ thống.
- **Hoàn tác trước:** Trước refactor lớn hoặc sửa logic nhạy cảm, tạo 1 bản sao lưu sạch từ trạng thái gốc (không ghi đè làm mất bản gốc qua các lần thử lại), và dọn rác tạm sau khi kiểm chứng xong.
- **Vệ sinh bí mật:** Tuyệt đối không in, ghi log, sao chép hoặc nhúng OAuth token, khóa riêng, mật khẩu hay dữ liệu nhạy cảm vào mã nguồn, `MEMORY.md`, báo cáo hoặc công cụ ngoài.
- **Điểm dừng cảnh báo:** Bắt buộc dừng và báo rõ cho người dùng trước mọi thao tác có nguy cơ mất dữ liệu hoặc không thể hoàn tác.

## 9. Đối soát Nhanh Đồng thời Trước Khi Kết thúc

1. Yêu cầu thực tế giải quyết trọn vẹn và kiểm soát đủ trường hợp biên.
2. Nguyên nhân gốc rễ xử lý triệt để; không mở lỗ hổng mới hay rò rỉ tài nguyên.
3. Có bằng chứng thực thi thực tế sau lần sửa cuối, loại trừ dương tính giả.
4. Đạt 100% chuẩn mã nguồn và chuẩn chuyên miền liên quan (không dòng trắng trong code, không lạm dụng `static`, không dấu vết AI/emoji).
5. Không chạm ranh giới đỏ, không để lại tệp tạm thừa trong dự án.
6. Cập nhật `MEMORY.md` tại chỗ (`<= 6.000` byte) nếu thay đổi kiến trúc, tệp lõi, lệnh hoặc bất biến.
7. Báo cáo ngắn gọn, trung thực, nêu rõ phạm vi đã kiểm chứng và liên kết đường dẫn tệp.

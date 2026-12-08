# WinUSB-ReverseTether Memory

## 1. Tong quan & Muc tieu
- Ung dung native C++17 tren Windows chia se mang PC sang dien thoai Android chua root qua cap USB (`adb reverse`), phuc vu dong thoi HTTP Forward, HTTPS `CONNECT` va SOCKS5 (RFC 1928) tren `127.0.0.1:<port>`.
- Khong phu thuoc thu vien C++ ben ngoai; su dung Win32 API (`CreateProcessA`, `CreateThread`, `WSAPoll`, `CRITICAL_SECTION`) va Winsock2 (`ws2_32`).

## 2. Cau truc & Tep loi
- `include/protocol_parser.hpp`, `src/protocol_parser.cpp`: Phan tich `host:port` (IPv4/domain/IPv6), viet lai HTTP proxy request va giai ma khung SOCKS5 `CONNECT`.
- `include/adb_bridge.hpp`, `src/adb_bridge.cpp`: Thuc thi `adb.exe` qua `CreateProcessA` + pipe an danh, tim `adb.exe` theo thu tu `PATH` -> cung thu muc exe -> `ANDROID_HOME` -> `ANDROID_SDK_ROOT` -> `%LOCALAPPDATA%\Android\Sdk` -> `C:\tools\scrcpy`, phan giai serial thiet bi, thiet lap/go `adb reverse`, chup snapshot va khoi phuc `global http_proxy`.
- `include/tunnel_server.hpp`, `src/tunnel_server.cpp`: Server TCP da luong tren `127.0.0.1` (bao ve `listenSocket` qua `CRITICAL_SECTION`, bat `TCP_NODELAY` cho upstream), tu nhan dien byte dau `0x05` (SOCKS5, tu choi ngay ma RFC 1928 `0x08`/`0x01`) hoac HTTP/HTTPS va chuyen tiep 2 chieu qua `WSAPoll`.
- `src/main.cpp`: Giao dien dong lenh (`--port`, `--serial`, `--adb`, `--no-global-proxy`, `--status`, `--restore`), bat `SetConsoleCtrlHandler` de don dep an toan khi dung.
- `src/gui_main.cpp`: Giao dien Win32 thuan (`UsbReverseTetherGUI.exe`), chup/khoi phuc trang thai proxy khi Stop/WM_CLOSE, luu `GuiApplicationState *` qua `GWLP_USERDATA`.
- `tests/test_reverse_tether.cpp`: Kiem thu unit cho parser/ADB helper va kiem thu tich hop loopback Winsock2.
- `build.py`, `.github/workflows/ci.yml`: Script bien dich tinh (`-static` / `/MT`) ra `bin/UsbReverseTether.exe`, `bin/UsbReverseTetherGUI.exe`, `bin/test_reverse_tether.exe` va CI (`push`, `pull_request`, `workflow_dispatch`) tren `windows-latest` cho `g++` va `cl`, kiem tra phu thuoc DLL tinh (`objdump -p`/`dumpbin`) va upload artifact.

## 3. Lenh Build, Kiem thu & Trien khai
- Bien dich va chay toan bo test: `python build.py` (tao `bin/UsbReverseTether.exe`, `bin/UsbReverseTetherGUI.exe`, `bin/test_reverse_tether.exe`).
- Tieu chi PASS: khong canh bao duoi `-Wall -Wextra -Werror -pedantic` / `/W4 /WX`, khong phu thuoc runtime DLL ngoai OS (`objdump -p`), `test_reverse_tether.exe` in `ALL_TESTS_PASSED`, cua so GUI mo va dong thoat ma `0`.
- Kiem thu thuc te qua USB: khoi dong `bin/UsbReverseTether.exe --port 18080 --serial <serial>`, gui request HTTP Forward, HTTP `CONNECT` va SOCKS5 IPv4 tu dien thoai qua `127.0.0.1:18080`, sau do chay `--restore` va xac minh `http_proxy` ve `null`.

## 4. Hop dong Ky thuat & Bat bien
- Tuan thu `GEMINI.md`: 0 dong trong trong toan bo `.hpp`/`.cpp`/`.py`, ngoac nhon `{}` xuong dong day du, chi dung C-style cast, ten day du khong viet tat, khong emoji/icon, khong `ALooper`, khong lam dung `static`.
- Bat buoc `#include <winsock2.h>` va `<ws2tcpip.h>` truoc `<windows.h>`.
- Luon truyen `-s <serial>` vao moi lenh `adb` thao tac thiet bi.
- Chup snapshot `settings get global http_proxy` truoc khi thay doi; khi khoi phuc trang thai rong phai chay `settings put global http_proxy :0` de xoa cache `ConnectivityService` truoc khi `settings delete global http_proxy`.

## 5. Quyet dinh Kien truc & Bay Ky thuat Da gap
- **Bay `WSAPoll` voi `INVALID_SOCKET`:** Tren Windows 10 1809 (`10.0.17763`), truyen `INVALID_SOCKET` trong mang `WSAPOLLFD` khien kernel tra co `POLLNVAL (0x4)`. Da xu ly bang cach nen mang `pollDescriptors` chi chua cac socket con mo (`pollCount`).
- **Bay giao thuc `adbd` khi test qua `toybox nc`:** Giao thuc `adbd` USB reverse chi co goi `CLSE`, khong ho tro TCP half-close; `nc -q` gui `shutdown(SHUT_WR)` ngay sau `printf` lam `adbd` dong ket noi truoc khi tra phan hoi. Khi kiem thu shell bang `nc`, can giu stdin mo cho phan hoi (`sleep 2`).
- **Bien dich tren host thieu MSVC C++ workload:** Host chi co VS2019 khong kem C++ tools va C-Free GCC 3.4.5, nen da cai `w64devkit` (`g++ 16.2.0`) vao `C:\tools\w64devkit\bin` va cau hinh CI kiem chung song song ca MinGW va MSVC.

## 6. Trang thai Hien tai & Dau viec Mo
- Hoan thien core C++17, Win32 GUI (`UsbReverseTetherGUI.exe`), test unit/loopback (bao gom IPv6/unsupported ATYP va query-only HTTP URI) va kiem thu USB thuc te tren Android 12.
- Da khac phuc hang SOCKS5 ATYP khong hop le, dong bo `listenSocket` khi dung server, bat `TCP_NODELAY` cho ket noi upstream va mo rong tu tim `adb.exe` trong Android SDK.

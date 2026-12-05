# WinUSB-ReverseTether — Cong cu Chia se Mang PC qua Cap USB (C++17 Windows)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20Android-green.svg)](README.vi.md)
[![Language](https://img.shields.io/badge/Language-C%2B%2B17%20Win32%20%2F%20Winsock2-orange.svg)](README.vi.md)
[![Root](https://img.shields.io/badge/Android%20Root-Not%20Required-brightgreen.svg)](README.vi.md)

[English](README.md) | [Tieng Viet](README.vi.md)

**WinUSB-ReverseTether** la cong cu chia se mang nguoc tu may tinh Windows sang dien thoai Android qua cap USB (**USB Reverse Tethering**), viet bang **C++17 thuan Win32 (`CreateProcessA`, `WSAPoll`)** va **Winsock2**. Du an cho phep dien thoai su dung mang day/Wi-Fi/VPN cua PC thong qua `adb reverse` ma **khong can root dien thoai** va **khong can cai them APK**.

---

## Muc luc

- [Tinh nang chinh](#tinh-nang-chinh)
- [Kien truc hoat dong](#kien-truc-hoat-dong)
- [Yeu cau he thong](#yeu-cau-he-thong)
- [Bien dich va Kiem thu tu dong](#bien-dich-va-kiem-thu-tu-dong)
- [Huong dan su dung](#huong-dan-su-dung)
- [Pham vi giao thuc va Gioi han](#pham-vi-giao-thuc-va-gioi-han)
- [Xu ly su co](#xu-ly-su-co)
- [Giay phep](#giay-phep)

---

## Tinh nang chinh

- **Khong can Root, khong can APK tren Android:** Dung `adb reverse` ket hop thiet lap `settings global http_proxy` co san cua he thong Android.
- **Ho tro song song HTTP/HTTPS CONNECT va SOCKS5 tren cung 1 cong:** Tu dong nhan dien byte dau tien cua ket noi (`0x05` la SOCKS5 RFC 1928, nguoc lai la HTTP Forward / HTTPS `CONNECT`) tren `127.0.0.1:<port>`.
- **Thuc thi thuan Win32 / Winsock2:** Khong dung thu vien C++ ben ngoai, khong goi `system()`, su dung `WSAPoll`, socket non-blocking va `CreateProcessA` voi anonymous pipe an toan.
- **Chup trang thai goc va Tu dong khoi phuc:** Luu lai gia tri `global http_proxy` truoc khi chay; khi bam `Ctrl+C` hoac dung `--restore`, chuong trinh dat `:0` de xoa cache `ConnectivityService` roi xoa/khoi phuc setting ve trang thai ban dau va go quy tac `adb reverse`.
- **Tuong thich ca MinGW-w64 va MSVC:** Bien dich sach khong canh bao duoi `-std=c++17 -Wall -Wextra -Werror -pedantic` (`g++`) va `/std:c++17 /W4 /WX` (`cl.exe`).

---

## Kien truc hoat dong

```text
+--------------------------+       Cap USB         +------------------------------+
|    Dien thoai Android    |  (adb reverse tcp)    |         May tinh PC          |
|                          |                       |                              |
|  Ung dung / Trinh duyet  |                       |  TunnelServer (127.0.0.1:P)  |
|   -> 127.0.0.1:<port>    | ====================> |   -> Phan luong giao thuc:   |
|      (HTTP / CONNECT     |   adbd <-> adb.exe    |      - HTTP Forward          |
|       hoac SOCKS5)       |                       |      - HTTPS CONNECT         |
|                          |                       |      - SOCKS5 CONNECT        |
|  adb_bridge snapshot:    |                       |   -> Chuyen tiep WSAPoll     |
|   global http_proxy      |                       |   -> Mang LAN / Wi-Fi / WAN  |
+--------------------------+                       +------------------------------+
```

---

## Yeu cau he thong

- **Windows 10 / 11 (x64):**
  - Co `adb.exe` trong `PATH` (hoac truyen qua tham so `--adb <duong-dan>`).
  - Neu tu bien dich tu ma nguon: can `g++` (MinGW-w64 / `w64devkit`) hoac MSVC `cl.exe` va Python 3.
- **Dien thoai Android:**
  - Da bat **Go loi USB (USB Debugging)** va chap nhan uy quyen may tinh.
  - Khong yeu cau root.

---

## Bien dich va Kiem thu tu dong

Chay lenh sau tai thu muc goc du an de bien dich `bin/UsbReverseTether.exe`, `bin/test_reverse_tether.exe` va chay toan bo kiem thu unit + loopback:

```powershell
python build.py
```

Hoac chi dinh trinh bien dich cu the:

```powershell
# MinGW-w64 (g++)
python build.py --compiler g++

# MSVC (tu Developer Command Prompt)
python build.py --compiler cl
```

Da kiem chung thanh cong ca test unit/loopback (`testProtocolParsers`, `testLoopbackTunnelIntegration`) lan test thuc te qua cap USB tren dien thoai Android 12 (HTTP Forward, HTTP `CONNECT`, SOCKS5 IPv4 va khoi phuc `http_proxy` ve `null`).

---

## Huong dan su dung

Bat chia se mang qua cap USB (mac dinh mo cong `18080` va tu dong gan `global http_proxy` tren dien thoai):

```powershell
.\bin\UsbReverseTether.exe
```

Cac tuy chon nang cao:

```powershell
# Chi dinh cong, serial thiet bi hoac duong dan adb.exe
.\bin\UsbReverseTether.exe --port 18080 --serial DEVICE_SERIAL --adb C:\tools\scrcpy\adb.exe

# Chi mo cong tunnel HTTP + SOCKS5, khong tu dong doi global http_proxy
.\bin\UsbReverseTether.exe --no-global-proxy

# Kiem tra trang thai global http_proxy va adb reverse hien tai
.\bin\UsbReverseTether.exe --status

# Khoi phuc thu cong global http_proxy va go ket noi adb reverse
.\bin\UsbReverseTether.exe --restore --port 18080
```

Nhan `Ctrl+C` trong cua so terminal de dung chia se mang va tu dong khoi phuc cau hinh mang goc cho dien thoai.

---

## Pham vi giao thuc va Gioi han

- **Ho tro:** Cac ket noi TCP qua **HTTP**, **HTTPS (`CONNECT`)** va **SOCKS5 (`CONNECT` IPv4 / IPv6 / Domain)**. Trinh duyet, WebView, CH Play va da so ung dung ton trong `global http_proxy` hoat dong ngay.
- **Gioi han:**
  - Cac ung dung bo qua cau hinh `global http_proxy` cua Android hoac can giao thuc UDP thuan (game, goi thoai UDP) can them mot ung dung `VpnService` phia dien thoai tro vao cong SOCKS5 (`127.0.0.1:18080`).
  - Giu cap USB ket noi on dinh trong suot phien chia se mang.

---

## Xu ly su co

- **`No authorized ADB device found`:** Mo khoa man hinh dien thoai, chay `adb devices` va bam cho phep go loi USB.
- **`Multiple authorized ADB devices connected`:** Truyen them `--serial <ma-thiet-bi>` lay tu `adb devices`.
- **Rut cap dot ngot khien dien thoai con luu proxy:** Cam lai cap USB va chay:
  ```powershell
  .\bin\UsbReverseTether.exe --restore
  ```

---

## Giay phep

Phat hanh theo [Giay phep MIT](LICENSE).

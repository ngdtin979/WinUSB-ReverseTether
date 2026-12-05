# WinUSB-ReverseTether — Native C++17 Windows USB Reverse-Tethering Engine

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20Android-green.svg)](README.md)
[![Language](https://img.shields.io/badge/Language-C%2B%2B17%20Win32%20%2F%20Winsock2-orange.svg)](README.md)
[![Root](https://img.shields.io/badge/Android%20Root-Not%20Required-brightgreen.svg)](README.md)

[English](README.md) | [Tieng Viet](README.vi.md)

**WinUSB-ReverseTether** is a zero-root, native C++17 Windows reverse-tethering engine built directly on **Win32 API (`CreateProcessA`, `WSAPoll`)** and **Winsock2**. It shares a Windows PC's wired Ethernet, Wi-Fi, or VPN connection to an Android device over a standard USB cable via `adb reverse` — without installing any APK on the phone or relying on external runtime frameworks.

---

## Table of Contents

- [Key Features](#key-features)
- [Precompiled Downloads](#precompiled-downloads)
- [Architecture](#architecture)
- [Prerequisites](#prerequisites)
- [Build and Automated Tests](#build-and-automated-tests)
- [Usage (GUI and CLI)](#usage-gui-and-cli)
- [Protocol Support and Limitations](#protocol-support-and-limitations)
- [Troubleshooting](#troubleshooting)
- [License](#license)

---

## Key Features

- **Zero APK / Zero Root Required on Android:** Uses native `adb reverse` port forwarding paired with Android's built-in `settings global http_proxy` or local SOCKS5-aware clients.
- **Dual-Protocol Proxy Engine on One Port:** Automatically inspects the first client byte (`0x05` vs ASCII HTTP method) and serves both **SOCKS5 (RFC 1928 NO-AUTH `CONNECT`)** and **HTTP/HTTPS (`CONNECT` tunneling + HTTP forward request rewriting)** concurrently on `127.0.0.1:<port>`.
- **Native Desktop GUI + CLI:** Includes both a standalone Win32 GUI (`UsbReverseTetherGUI.exe` with device selector, live traffic counters, and session logs) and a scriptable console binary (`UsbReverseTether.exe`).
- **Standalone Static Binaries:** Compiled with `-static` (MinGW-w64) / `/MT` (MSVC) so `UsbReverseTetherGUI.exe` and `UsbReverseTether.exe` depend only on standard Windows OS DLLs (`KERNEL32`, `USER32`, `GDI32`, `COMCTL32`, `WS2_32`).
- **Dual-Compiler Verified:** Builds cleanly with zero warnings under both **MinGW-w64 (`g++ -std=c++17 -Wall -Wextra -Werror -pedantic`)** and **MSVC (`cl /std:c++17 /W4 /WX`)**.

---

## Precompiled Downloads

Ready-to-run Windows x64 binaries (`UsbReverseTetherGUI.exe` and `UsbReverseTether.exe`) with SHA-256 checksums are published on the [GitHub Releases](https://github.com/ngdtin979/WinUSB-ReverseTether/releases) page. Download, extract, connect your Android phone with USB Debugging enabled, and double-click `UsbReverseTetherGUI.exe`.

---

## Architecture

```text
+--------------------------+       USB Cable       +------------------------------+
|      Android Device      |  (adb reverse tcp)    |          Windows PC          |
|                          |                       |                              |
|  Apps / Browser          |                       |  TunnelServer (127.0.0.1:P)  |
|   -> 127.0.0.1:<port>    | ====================> |   -> Protocol dispatch:      |
|      (HTTP / CONNECT     |   adbd <-> adb.exe    |      - HTTP Forward          |
|       or SOCKS5)         |                       |      - HTTPS CONNECT         |
|                          |                       |      - SOCKS5 CONNECT        |
|  adb_bridge snapshot:    |                       |   -> WSAPoll relay           |
|   global http_proxy      |                       |   -> PC LAN / Wi-Fi / WAN    |
+--------------------------+                       +------------------------------+
```

---

## Prerequisites

- **Windows 10 / 11 (x64):**
  - **ADB (`adb.exe`)** in `PATH` (or passed explicitly via `--adb <path>`).
  - **C++17 Compiler (to build from source):** MinGW-w64 `g++` or Visual Studio MSVC `cl.exe`, plus Python 3 for `build.py`.
- **Android Device:**
  - **USB Debugging** enabled in Developer Options and authorized on the host PC.
  - No root access required.

---

## Build and Automated Tests

Compile `bin/UsbReverseTether.exe`, `bin/UsbReverseTetherGUI.exe`, and `bin/test_reverse_tether.exe`, then run unit and loopback integration tests:

```powershell
python build.py
```

Select a compiler explicitly when needed:

```powershell
# MinGW-w64 (g++)
python build.py --compiler g++

# MSVC (from Developer Command Prompt)
python build.py --compiler cl
```

The test suite (`tests/test_reverse_tether.cpp`) verifies:
- Host/port parsing (IPv4, domain, bracketed IPv6, out-of-range rejection)
- HTTP `CONNECT` and absolute-URI HTTP proxy request rewriting
- SOCKS5 IPv4, domain, and IPv6 `CONNECT` frame decoding
- `adb devices` parser and Windows command-line argument quoting
- Live Winsock2 loopback integration across HTTP forward, HTTP `CONNECT`, SOCKS5 IPv4, and SOCKS5 domain tunnels

End-to-end live USB tests were also verified on physical hardware (OPPO CPH2339, Android 12) across HTTP forward, HTTP `CONNECT`, SOCKS5 IPv4, and clean `http_proxy` restoration.

---

## Usage (GUI and CLI)

### GUI Mode

Launch `.\bin\UsbReverseTetherGUI.exe` (or the downloaded release executable):
1. Select your Android device in the **Device** dropdown (click **Refresh** if plugged in after launch).
2. Keep port `18080` (or choose another port) and verify **Set Android global http_proxy** is checked.
3. Click **Start Sharing** to open the USB tunnel and view live connection and byte counters.
4. Click **Stop Sharing** (or close the window) to stop and automatically restore the phone's original `http_proxy`. Use **Restore Phone** anytime to clear leftover proxy/reverse state.

### CLI Mode

Start reverse tethering (defaults to port `18080` and sets Android `global http_proxy`):

```powershell
.\bin\UsbReverseTether.exe
```

Use custom options:

```powershell
# Specify custom port, device serial, or adb path
.\bin\UsbReverseTether.exe --port 18080 --serial DEVICE_SERIAL --adb C:\tools\scrcpy\adb.exe

# Open the USB HTTP + SOCKS5 tunnel without changing Android global http_proxy
.\bin\UsbReverseTether.exe --no-global-proxy

# Check current Android global http_proxy and active adb reverse tunnels
.\bin\UsbReverseTether.exe --status

# Manually restore global http_proxy and remove the adb reverse tunnel
.\bin\UsbReverseTether.exe --restore --port 18080
```

Press `Ctrl+C` in the terminal to stop the tunnel and automatically restore the phone's previous proxy configuration.

---

## Protocol Support and Limitations

- **Supported:** TCP-based **HTTP**, **HTTPS (`CONNECT`)**, and **SOCKS5 (`CONNECT` IPv4 / IPv6 / Domain)** traffic. Most browsers, `WebView`, Play Store downloads, and HTTP-proxy-aware apps work immediately through `global http_proxy`.
- **Limitations:**
  - Apps that ignore Android's `global http_proxy` setting (or require raw UDP / ICMP) need an Android `VpnService` client that routes TUN packets into the local SOCKS5 port (`127.0.0.1:18080`) or a dedicated VPN-based tethering tool.
  - Because ADB port forwarding runs over TCP inside the `adbd` USB stream, keep the USB cable connected while tethering is active.

---

## Troubleshooting

- **`No authorized ADB device found`:** Unlock the phone, run `adb devices`, and accept the USB debugging prompt.
- **`Multiple authorized ADB devices connected`:** Pass `--serial <id>` from `adb devices`.
- **Phone still tries to use proxy after unexpected disconnect or crash:** Reconnect the USB cable and run:
  ```powershell
  .\bin\UsbReverseTether.exe --restore
  ```
- **Port already in use (`bind` error):** Choose another port with `--port <number>`.

---

## License

This project is licensed under the [MIT License](LICENSE).

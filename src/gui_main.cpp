#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "adb_bridge.hpp"
#include "tunnel_server.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commctrl.h>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
namespace
{
enum ControlIdentifier
{
    ControlDeviceComboBox = 1001,
    ControlRefreshButton = 1002,
    ControlPortEdit = 1003,
    ControlGlobalProxyCheckBox = 1004,
    ControlAdbPathEdit = 1005,
    ControlStartButton = 1006,
    ControlStopButton = 1007,
    ControlRestoreButton = 1008,
    ControlStatusLabel = 1009,
    ControlStatisticsLabel = 1010,
    ControlLogEdit = 1011,
    TimerRefreshStatistics = 2001
};
struct GuiApplicationState
{
    HWND mainWindowHandle;
    HWND deviceComboBoxHandle;
    HWND refreshButtonHandle;
    HWND portEditHandle;
    HWND globalProxyCheckBoxHandle;
    HWND adbPathEditHandle;
    HWND startButtonHandle;
    HWND stopButtonHandle;
    HWND restoreButtonHandle;
    HWND statusLabelHandle;
    HWND statisticsLabelHandle;
    HWND logEditHandle;
    HFONT uiFontHandle;
    HFONT logFontHandle;
    std::vector<reverse_tether::AdbDeviceEntry> discoveredDevices;
    reverse_tether::TunnelServer tunnelServer;
    reverse_tether::AndroidProxySnapshot baselineSnapshot;
    std::string activeAdbExecutable;
    std::string activeDeviceSerial;
    uint16_t activePort;
    bool sharingActive;
    bool proxyModified;
};
std::string readControlText(HWND controlHandle)
{
    int textLength = GetWindowTextLengthA(controlHandle);
    if (textLength <= 0)
    {
        return "";
    }
    std::vector<char> buffer((size_t)textLength + 1, '\0');
    GetWindowTextA(controlHandle, &buffer[0], textLength + 1);
    return std::string(&buffer[0]);
}
bool parsePortString(const std::string &portText, uint16_t &parsedPort)
{
    if (portText.empty() || portText.size() > 5)
    {
        return false;
    }
    unsigned int numericValue = 0;
    for (size_t index = 0; index < portText.size(); ++index)
    {
        if (std::isdigit((unsigned char)portText[index]) == 0)
        {
            return false;
        }
        numericValue = numericValue * 10U + (unsigned int)(portText[index] - '0');
    }
    if (numericValue == 0 || numericValue > 65535U)
    {
        return false;
    }
    parsedPort = (uint16_t)numericValue;
    return true;
}
std::string formatByteCount(long long byteCount)
{
    char formattedBuffer[64];
    if (byteCount < 1024LL)
    {
        std::snprintf(formattedBuffer, sizeof(formattedBuffer), "%lld B", byteCount);
    }
    else if (byteCount < 1048576LL)
    {
        std::snprintf(formattedBuffer, sizeof(formattedBuffer), "%.1f KB", (double)byteCount / 1024.0);
    }
    else if (byteCount < 1073741824LL)
    {
        std::snprintf(formattedBuffer, sizeof(formattedBuffer), "%.2f MB", (double)byteCount / 1048576.0);
    }
    else
    {
        std::snprintf(formattedBuffer, sizeof(formattedBuffer), "%.2f GB", (double)byteCount / 1073741824.0);
    }
    return std::string(formattedBuffer);
}
void appendLogMessage(GuiApplicationState *state, const std::string &messageText)
{
    if (state == nullptr || state->logEditHandle == nullptr)
    {
        return;
    }
    SYSTEMTIME localTime;
    std::memset(&localTime, 0, sizeof(localTime));
    GetLocalTime(&localTime);
    char prefixBuffer[32];
    std::snprintf(prefixBuffer, sizeof(prefixBuffer), "[%02u:%02u:%02u] ",
        (unsigned int)localTime.wHour, (unsigned int)localTime.wMinute, (unsigned int)localTime.wSecond);
    std::string entryLine = std::string(prefixBuffer) + messageText + "\r\n";
    int currentLength = GetWindowTextLengthA(state->logEditHandle);
    if (currentLength > 24000)
    {
        SetWindowTextA(state->logEditHandle, "");
        currentLength = 0;
    }
    SendMessageA(state->logEditHandle, EM_SETSEL, (WPARAM)currentLength, (LPARAM)currentLength);
    SendMessageA(state->logEditHandle, EM_REPLACESEL, FALSE, (LPARAM)entryLine.c_str());
}
void updateControlStates(GuiApplicationState *state)
{
    BOOL idleEnabled = state->sharingActive ? FALSE : TRUE;
    BOOL activeEnabled = state->sharingActive ? TRUE : FALSE;
    EnableWindow(state->deviceComboBoxHandle, idleEnabled);
    EnableWindow(state->refreshButtonHandle, idleEnabled);
    EnableWindow(state->portEditHandle, idleEnabled);
    EnableWindow(state->globalProxyCheckBoxHandle, idleEnabled);
    EnableWindow(state->adbPathEditHandle, idleEnabled);
    EnableWindow(state->startButtonHandle, idleEnabled);
    EnableWindow(state->restoreButtonHandle, idleEnabled);
    EnableWindow(state->stopButtonHandle, activeEnabled);
}
void updateStatusDisplay(GuiApplicationState *state)
{
    if (state->sharingActive)
    {
        std::string statusText = "Status: Active (127.0.0.1:" + std::to_string((unsigned int)state->activePort) + " -> " + state->activeDeviceSerial + ")";
        SetWindowTextA(state->statusLabelHandle, statusText.c_str());
    }
    else
    {
        SetWindowTextA(state->statusLabelHandle, "Status: Stopped");
    }
    reverse_tether::TunnelStatistics statistics = state->tunnelServer.getStatistics();
    std::string phoneToPc = formatByteCount(statistics.bytesFromPhone);
    std::string pcToPhone = formatByteCount(statistics.bytesFromNetwork);
    std::string statisticsText = "Connections: " + std::to_string(statistics.activeConnections) + " active / " +
        std::to_string(statistics.totalConnections) + " total | Phone->PC: " + phoneToPc + " | PC->Phone: " + pcToPhone;
    SetWindowTextA(state->statisticsLabelHandle, statisticsText.c_str());
}
void refreshDeviceList(GuiApplicationState *state)
{
    std::string adbInput = readControlText(state->adbPathEditHandle);
    std::string adbExecutable = reverse_tether::resolveAdbExecutablePath(adbInput);
    SendMessageA(state->deviceComboBoxHandle, CB_RESETCONTENT, 0, 0);
    state->discoveredDevices.clear();
    reverse_tether::AdbCommandResult commandResult;
    std::string errorMessage;
    if (!reverse_tether::runAdbCommand(adbExecutable, {"devices"}, commandResult, errorMessage) || commandResult.exitCode != 0)
    {
        if (errorMessage.empty())
        {
            errorMessage = "adb devices returned exit code " + std::to_string(commandResult.exitCode);
        }
        SendMessageA(state->deviceComboBoxHandle, CB_ADDSTRING, 0, (LPARAM)"(ADB unavailable - check path)");
        SendMessageA(state->deviceComboBoxHandle, CB_SETCURSEL, 0, 0);
        appendLogMessage(state, "Refresh failed: " + errorMessage);
        return;
    }
    state->discoveredDevices = reverse_tether::parseAdbDevicesOutput(commandResult.output);
    if (state->discoveredDevices.empty())
    {
        SendMessageA(state->deviceComboBoxHandle, CB_ADDSTRING, 0, (LPARAM)"(No Android device detected)");
        SendMessageA(state->deviceComboBoxHandle, CB_SETCURSEL, 0, 0);
        appendLogMessage(state, "No Android devices found over USB/ADB.");
        return;
    }
    int preferredSelection = 0;
    bool foundAuthorized = false;
    for (size_t index = 0; index < state->discoveredDevices.size(); ++index)
    {
        const reverse_tether::AdbDeviceEntry &entry = state->discoveredDevices[index];
        std::string label = entry.serial + " [" + entry.state + "]";
        SendMessageA(state->deviceComboBoxHandle, CB_ADDSTRING, 0, (LPARAM)label.c_str());
        if (!foundAuthorized && entry.state == "device")
        {
            preferredSelection = (int)index;
            foundAuthorized = true;
        }
    }
    SendMessageA(state->deviceComboBoxHandle, CB_SETCURSEL, (WPARAM)preferredSelection, 0);
    appendLogMessage(state, "Detected " + std::to_string(state->discoveredDevices.size()) + " ADB device(s).");
}
bool getSelectedDeviceEntry(GuiApplicationState *state, reverse_tether::AdbDeviceEntry &selectedEntry, std::string &errorMessage)
{
    if (state->discoveredDevices.empty())
    {
        errorMessage = "No Android device detected. Connect USB debugging and click Refresh.";
        return false;
    }
    int selectedIndex = (int)SendMessageA(state->deviceComboBoxHandle, CB_GETCURSEL, 0, 0);
    if (selectedIndex < 0 || (size_t)selectedIndex >= state->discoveredDevices.size())
    {
        errorMessage = "Select an Android device from the list.";
        return false;
    }
    selectedEntry = state->discoveredDevices[(size_t)selectedIndex];
    return true;
}
void startReverseSharing(GuiApplicationState *state)
{
    if (state->sharingActive)
    {
        return;
    }
    reverse_tether::AdbDeviceEntry selectedDevice;
    std::string errorMessage;
    if (!getSelectedDeviceEntry(state, selectedDevice, errorMessage))
    {
        appendLogMessage(state, "Start failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONWARNING | MB_OK);
        return;
    }
    if (selectedDevice.state != "device")
    {
        errorMessage = "Selected device '" + selectedDevice.serial + "' is in state '" + selectedDevice.state + "' instead of 'device'. Authorize USB debugging first.";
        appendLogMessage(state, "Start failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONWARNING | MB_OK);
        return;
    }
    uint16_t tunnelPort = 0;
    std::string portInput = readControlText(state->portEditHandle);
    if (!parsePortString(portInput, tunnelPort))
    {
        errorMessage = "Invalid port '" + portInput + "'. Enter a number between 1 and 65535.";
        appendLogMessage(state, "Start failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONWARNING | MB_OK);
        return;
    }
    std::string adbExecutable = reverse_tether::resolveAdbExecutablePath(readControlText(state->adbPathEditHandle));
    reverse_tether::AndroidProxySnapshot snapshot;
    if (!reverse_tether::captureAndroidProxySnapshot(adbExecutable, selectedDevice.serial, snapshot, errorMessage))
    {
        appendLogMessage(state, "Start failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONERROR | MB_OK);
        return;
    }
    if (!state->tunnelServer.start(tunnelPort, errorMessage))
    {
        appendLogMessage(state, "Start failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONERROR | MB_OK);
        return;
    }
    if (!reverse_tether::setupReverseTunnel(adbExecutable, selectedDevice.serial, tunnelPort, errorMessage))
    {
        state->tunnelServer.requestStop();
        state->tunnelServer.waitForStop();
        appendLogMessage(state, "Start failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONERROR | MB_OK);
        return;
    }
    bool applyProxy = (SendMessageA(state->globalProxyCheckBoxHandle, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool proxyModified = false;
    if (applyProxy)
    {
        if (!reverse_tether::applyAndroidGlobalProxy(adbExecutable, selectedDevice.serial, tunnelPort, errorMessage))
        {
            std::string cleanupError;
            reverse_tether::removeReverseTunnel(adbExecutable, selectedDevice.serial, tunnelPort, cleanupError);
            state->tunnelServer.requestStop();
            state->tunnelServer.waitForStop();
            appendLogMessage(state, "Start failed: " + errorMessage);
            MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONERROR | MB_OK);
            return;
        }
        proxyModified = true;
    }
    state->baselineSnapshot = snapshot;
    state->activeAdbExecutable = adbExecutable;
    state->activeDeviceSerial = selectedDevice.serial;
    state->activePort = tunnelPort;
    state->sharingActive = true;
    state->proxyModified = proxyModified;
    updateControlStates(state);
    updateStatusDisplay(state);
    appendLogMessage(state, "Started on 127.0.0.1:" + std::to_string((unsigned int)tunnelPort) + " for " + selectedDevice.serial +
        " (HTTP/HTTPS CONNECT + SOCKS5, global http_proxy=" + (proxyModified ? ("127.0.0.1:" + std::to_string((unsigned int)tunnelPort)) : "unchanged") + ").");
}
void stopReverseSharing(GuiApplicationState *state)
{
    if (!state->sharingActive)
    {
        return;
    }
    if (state->proxyModified)
    {
        std::string restoreError;
        if (!reverse_tether::restoreAndroidGlobalProxy(state->activeAdbExecutable, state->activeDeviceSerial, state->baselineSnapshot, restoreError))
        {
            appendLogMessage(state, "Warning restoring proxy: " + restoreError);
        }
        else
        {
            appendLogMessage(state, "Restored Android global http_proxy on " + state->activeDeviceSerial + ".");
        }
    }
    std::string removeError;
    if (!reverse_tether::removeReverseTunnel(state->activeAdbExecutable, state->activeDeviceSerial, state->activePort, removeError))
    {
        appendLogMessage(state, "Warning removing reverse tunnel: " + removeError);
    }
    else
    {
        appendLogMessage(state, "Removed adb reverse tcp:" + std::to_string((unsigned int)state->activePort) + ".");
    }
    state->tunnelServer.requestStop();
    state->tunnelServer.waitForStop();
    reverse_tether::TunnelStatistics statistics = state->tunnelServer.getStatistics();
    appendLogMessage(state, "Stopped. Total connections=" + std::to_string(statistics.totalConnections) +
        ", Phone->PC=" + formatByteCount(statistics.bytesFromPhone) +
        ", PC->Phone=" + formatByteCount(statistics.bytesFromNetwork) + ".");
    state->sharingActive = false;
    state->proxyModified = false;
    updateControlStates(state);
    updateStatusDisplay(state);
}
void restoreSelectedPhone(GuiApplicationState *state)
{
    reverse_tether::AdbDeviceEntry selectedDevice;
    std::string errorMessage;
    if (!getSelectedDeviceEntry(state, selectedDevice, errorMessage))
    {
        appendLogMessage(state, "Restore failed: " + errorMessage);
        MessageBoxA(state->mainWindowHandle, errorMessage.c_str(), "WinUSB-ReverseTether", MB_ICONWARNING | MB_OK);
        return;
    }
    uint16_t tunnelPort = 18080;
    parsePortString(readControlText(state->portEditHandle), tunnelPort);
    std::string adbExecutable = reverse_tether::resolveAdbExecutablePath(readControlText(state->adbPathEditHandle));
    reverse_tether::AndroidProxySnapshot emptySnapshot;
    emptySnapshot.captured = true;
    emptySnapshot.wasEmpty = true;
    if (!reverse_tether::restoreAndroidGlobalProxy(adbExecutable, selectedDevice.serial, emptySnapshot, errorMessage))
    {
        appendLogMessage(state, "Restore proxy warning: " + errorMessage);
    }
    if (!reverse_tether::removeReverseTunnel(adbExecutable, selectedDevice.serial, tunnelPort, errorMessage))
    {
        appendLogMessage(state, "Remove reverse note: " + errorMessage);
    }
    appendLogMessage(state, "Restore completed for " + selectedDevice.serial + " (global http_proxy cleared, tcp:" + std::to_string((unsigned int)tunnelPort) + " removed).");
}
HWND createChildControl(HWND parentWindow, const char *className, const char *windowText, DWORD style, DWORD extendedStyle, int x, int y, int width, int height, int controlId, HFONT fontHandle)
{
    HWND controlHandle = CreateWindowExA(extendedStyle, className, windowText, WS_CHILD | WS_VISIBLE | style,
        x, y, width, height, parentWindow, (HMENU)(uintptr_t)controlId, GetModuleHandleA(nullptr), nullptr);
    if (controlHandle != nullptr && fontHandle != nullptr)
    {
        SendMessageA(controlHandle, WM_SETFONT, (WPARAM)fontHandle, TRUE);
    }
    return controlHandle;
}
void createMainWindowControls(HWND windowHandle, GuiApplicationState *state)
{
    state->uiFontHandle = CreateFontA(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    state->logFontHandle = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    createChildControl(windowHandle, "STATIC", "Device:", SS_LEFT, 0, 16, 18, 85, 22, 0, state->uiFontHandle);
    state->deviceComboBoxHandle = createChildControl(windowHandle, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 106, 15, 346, 160, ControlDeviceComboBox, state->uiFontHandle);
    state->refreshButtonHandle = createChildControl(windowHandle, "BUTTON", "Refresh", BS_PUSHBUTTON | WS_TABSTOP, 0, 462, 14, 96, 26, ControlRefreshButton, state->uiFontHandle);
    createChildControl(windowHandle, "STATIC", "Port:", SS_LEFT, 0, 16, 54, 85, 22, 0, state->uiFontHandle);
    state->portEditHandle = createChildControl(windowHandle, "EDIT", "18080", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 106, 51, 90, 24, ControlPortEdit, state->uiFontHandle);
    state->globalProxyCheckBoxHandle = createChildControl(windowHandle, "BUTTON", "Set Android global http_proxy", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 212, 53, 250, 22, ControlGlobalProxyCheckBox, state->uiFontHandle);
    SendMessageA(state->globalProxyCheckBoxHandle, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    createChildControl(windowHandle, "STATIC", "ADB Path:", SS_LEFT, 0, 16, 90, 85, 22, 0, state->uiFontHandle);
    std::string detectedAdb = reverse_tether::resolveAdbExecutablePath("");
    state->adbPathEditHandle = createChildControl(windowHandle, "EDIT", detectedAdb.c_str(), ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 106, 87, 452, 24, ControlAdbPathEdit, state->uiFontHandle);
    state->startButtonHandle = createChildControl(windowHandle, "BUTTON", "Start Sharing", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 16, 126, 168, 32, ControlStartButton, state->uiFontHandle);
    state->stopButtonHandle = createChildControl(windowHandle, "BUTTON", "Stop Sharing", BS_PUSHBUTTON | WS_TABSTOP, 0, 198, 126, 168, 32, ControlStopButton, state->uiFontHandle);
    state->restoreButtonHandle = createChildControl(windowHandle, "BUTTON", "Restore Phone", BS_PUSHBUTTON | WS_TABSTOP, 0, 380, 126, 178, 32, ControlRestoreButton, state->uiFontHandle);
    state->statusLabelHandle = createChildControl(windowHandle, "STATIC", "Status: Stopped", SS_LEFT | SS_NOPREFIX, 0, 16, 172, 542, 20, ControlStatusLabel, state->uiFontHandle);
    state->statisticsLabelHandle = createChildControl(windowHandle, "STATIC", "Connections: 0 active / 0 total | Phone->PC: 0 B | PC->Phone: 0 B", SS_LEFT | SS_NOPREFIX, 0, 16, 196, 542, 20, ControlStatisticsLabel, state->uiFontHandle);
    state->logEditHandle = createChildControl(windowHandle, "EDIT", "", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, WS_EX_CLIENTEDGE, 16, 224, 542, 222, ControlLogEdit, state->logFontHandle);
    updateControlStates(state);
    updateStatusDisplay(state);
    appendLogMessage(state, "WinUSB-ReverseTether GUI ready.");
    refreshDeviceList(state);
    SetTimer(windowHandle, TimerRefreshStatistics, 500, nullptr);
}
LRESULT CALLBACK mainWindowProcedure(HWND windowHandle, UINT message, WPARAM wordParameter, LPARAM longParameter)
{
    if (message == WM_NCCREATE)
    {
        CREATESTRUCTA *createStructure = (CREATESTRUCTA *)longParameter;
        if (createStructure != nullptr)
        {
            SetWindowLongPtrA(windowHandle, GWLP_USERDATA, (LONG_PTR)createStructure->lpCreateParams);
        }
        return DefWindowProcA(windowHandle, message, wordParameter, longParameter);
    }
    GuiApplicationState *state = (GuiApplicationState *)GetWindowLongPtrA(windowHandle, GWLP_USERDATA);
    if (state == nullptr)
    {
        return DefWindowProcA(windowHandle, message, wordParameter, longParameter);
    }
    if (message == WM_CREATE)
    {
        state->mainWindowHandle = windowHandle;
        createMainWindowControls(windowHandle, state);
        return 0;
    }
    else if (message == WM_TIMER)
    {
        if (wordParameter == TimerRefreshStatistics)
        {
            updateStatusDisplay(state);
        }
        return 0;
    }
    else if (message == WM_COMMAND)
    {
        int controlId = (int)LOWORD(wordParameter);
        int notificationCode = (int)HIWORD(wordParameter);
        if (notificationCode == BN_CLICKED)
        {
            if (controlId == ControlRefreshButton)
            {
                refreshDeviceList(state);
            }
            else if (controlId == ControlStartButton)
            {
                startReverseSharing(state);
            }
            else if (controlId == ControlStopButton)
            {
                stopReverseSharing(state);
            }
            else if (controlId == ControlRestoreButton)
            {
                restoreSelectedPhone(state);
            }
        }
        return 0;
    }
    else if (message == WM_CLOSE)
    {
        if (state->sharingActive)
        {
            stopReverseSharing(state);
        }
        DestroyWindow(windowHandle);
        return 0;
    }
    else if (message == WM_DESTROY)
    {
        KillTimer(windowHandle, TimerRefreshStatistics);
        if (state->sharingActive)
        {
            stopReverseSharing(state);
        }
        if (state->uiFontHandle != nullptr)
        {
            DeleteObject(state->uiFontHandle);
            state->uiFontHandle = nullptr;
        }
        if (state->logFontHandle != nullptr)
        {
            DeleteObject(state->logFontHandle);
            state->logFontHandle = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(windowHandle, message, wordParameter, longParameter);
}
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previousInstance, LPSTR commandLine, int showCommand)
{
    (void)previousInstance;
    (void)commandLine;
    INITCOMMONCONTROLSEX commonControls;
    std::memset(&commonControls, 0, sizeof(commonControls));
    commonControls.dwSize = sizeof(INITCOMMONCONTROLSEX);
    commonControls.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&commonControls);
    const char *windowClassName = "WinUsbReverseTetherMainWindow";
    WNDCLASSEXA windowClass;
    std::memset(&windowClass, 0, sizeof(windowClass));
    windowClass.cbSize = sizeof(WNDCLASSEXA);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = &mainWindowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    windowClass.hbrBackground = (HBRUSH)(uintptr_t)(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = windowClassName;
    if (RegisterClassExA(&windowClass) == 0)
    {
        MessageBoxA(nullptr, "Failed to register main window class.", "WinUSB-ReverseTether", MB_ICONERROR | MB_OK);
        return 1;
    }
    DWORD windowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT desiredClientArea;
    desiredClientArea.left = 0;
    desiredClientArea.top = 0;
    desiredClientArea.right = 574;
    desiredClientArea.bottom = 462;
    AdjustWindowRectEx(&desiredClientArea, windowStyle, FALSE, 0);
    int windowWidth = desiredClientArea.right - desiredClientArea.left;
    int windowHeight = desiredClientArea.bottom - desiredClientArea.top;
    RECT workArea;
    std::memset(&workArea, 0, sizeof(workArea));
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &workArea, 0);
    int positionX = workArea.left + ((workArea.right - workArea.left) - windowWidth) / 2;
    int positionY = workArea.top + ((workArea.bottom - workArea.top) - windowHeight) / 2;
    GuiApplicationState applicationState;
    applicationState.mainWindowHandle = nullptr;
    applicationState.deviceComboBoxHandle = nullptr;
    applicationState.refreshButtonHandle = nullptr;
    applicationState.portEditHandle = nullptr;
    applicationState.globalProxyCheckBoxHandle = nullptr;
    applicationState.adbPathEditHandle = nullptr;
    applicationState.startButtonHandle = nullptr;
    applicationState.stopButtonHandle = nullptr;
    applicationState.restoreButtonHandle = nullptr;
    applicationState.statusLabelHandle = nullptr;
    applicationState.statisticsLabelHandle = nullptr;
    applicationState.logEditHandle = nullptr;
    applicationState.uiFontHandle = nullptr;
    applicationState.logFontHandle = nullptr;
    applicationState.baselineSnapshot.captured = false;
    applicationState.baselineSnapshot.wasEmpty = true;
    applicationState.activePort = 18080;
    applicationState.sharingActive = false;
    applicationState.proxyModified = false;
    HWND windowHandle = CreateWindowExA(0, windowClassName, "WinUSB-ReverseTether", windowStyle,
        positionX, positionY, windowWidth, windowHeight, nullptr, nullptr, instance, (void *)&applicationState);
    if (windowHandle == nullptr)
    {
        MessageBoxA(nullptr, "Failed to create main window.", "WinUSB-ReverseTether", MB_ICONERROR | MB_OK);
        return 1;
    }
    ShowWindow(windowHandle, showCommand);
    UpdateWindow(windowHandle);
    MSG messageData;
    std::memset(&messageData, 0, sizeof(messageData));
    while (GetMessageA(&messageData, nullptr, 0, 0) > 0)
    {
        if (IsDialogMessageA(windowHandle, &messageData) == FALSE)
        {
            TranslateMessage(&messageData);
            DispatchMessageA(&messageData);
        }
    }
    return (int)messageData.wParam;
}

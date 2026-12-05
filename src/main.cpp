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
#include <windows.h>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <string>
namespace
{
volatile LONG globalStopRequested = 0;
BOOL WINAPI handleConsoleControl(DWORD controlType)
{
    if (controlType == CTRL_C_EVENT || controlType == CTRL_BREAK_EVENT || controlType == CTRL_CLOSE_EVENT)
    {
        InterlockedExchange(&globalStopRequested, 1);
        return TRUE;
    }
    return FALSE;
}
void printUsage()
{
    std::cout << "WinUSB-ReverseTether - Native Windows USB Reverse-Tethering Engine\n"
              << "Usage:\n"
              << "  UsbReverseTether.exe [options]\n\n"
              << "Options:\n"
              << "  --port <1-65535>     Loopback proxy port shared to Android (default: 18080)\n"
              << "  --serial <serial>    Target ADB device serial\n"
              << "  --adb <path>         Explicit path to adb.exe\n"
              << "  --no-global-proxy    Skip setting Android global http_proxy\n"
              << "  --status             Show current Android global http_proxy and reverse rules\n"
              << "  --restore            Clear global http_proxy and remove reverse tunnel for --port\n"
              << "  -h, --help           Show this help message\n";
}
bool parsePortOption(const std::string &portText, uint16_t &parsedPort)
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
}
int main(int argc, char *argv[])
{
    uint16_t tunnelPort = 18080;
    std::string requestedSerial;
    std::string requestedAdbPath;
    bool applyGlobalProxy = true;
    bool statusMode = false;
    bool restoreMode = false;
    for (int index = 1; index < argc; ++index)
    {
        std::string argument = argv[index];
        if (argument == "-h" || argument == "--help")
        {
            printUsage();
            return 0;
        }
        else if (argument == "--port")
        {
            if (index + 1 >= argc || !parsePortOption(argv[index + 1], tunnelPort))
            {
                std::cerr << "Error: invalid or missing value for --port.\n";
                return 1;
            }
            ++index;
        }
        else if (argument == "--serial")
        {
            if (index + 1 >= argc)
            {
                std::cerr << "Error: missing value for --serial.\n";
                return 1;
            }
            requestedSerial = argv[index + 1];
            ++index;
        }
        else if (argument == "--adb")
        {
            if (index + 1 >= argc)
            {
                std::cerr << "Error: missing value for --adb.\n";
                return 1;
            }
            requestedAdbPath = argv[index + 1];
            ++index;
        }
        else if (argument == "--no-global-proxy")
        {
            applyGlobalProxy = false;
        }
        else if (argument == "--status")
        {
            statusMode = true;
        }
        else if (argument == "--restore")
        {
            restoreMode = true;
        }
        else
        {
            std::cerr << "Error: unknown option '" << argument << "'. Use --help for usage.\n";
            return 1;
        }
    }
    std::string adbExecutable = reverse_tether::resolveAdbExecutablePath(requestedAdbPath);
    std::string deviceSerial;
    std::string errorMessage;
    if (!reverse_tether::resolveAuthorizedDeviceSerial(adbExecutable, requestedSerial, deviceSerial, errorMessage))
    {
        std::cerr << "Error: " << errorMessage << "\n";
        return 1;
    }
    if (statusMode)
    {
        reverse_tether::AndroidProxySnapshot snapshot;
        if (!reverse_tether::captureAndroidProxySnapshot(adbExecutable, deviceSerial, snapshot, errorMessage))
        {
            std::cerr << "Error: " << errorMessage << "\n";
            return 1;
        }
        std::string reverseList;
        if (!reverse_tether::queryReverseTunnelStatus(adbExecutable, deviceSerial, reverseList, errorMessage))
        {
            std::cerr << "Error: " << errorMessage << "\n";
            return 1;
        }
        std::cout << "Device serial       : " << deviceSerial << "\n";
        std::cout << "Global http_proxy   : " << (snapshot.wasEmpty ? "null" : snapshot.originalValue) << "\n";
        std::cout << "ADB reverse tunnels : " << (reverseList.empty() ? "(none)" : reverseList) << "\n";
        return 0;
    }
    if (restoreMode)
    {
        reverse_tether::AndroidProxySnapshot emptySnapshot;
        emptySnapshot.captured = true;
        emptySnapshot.wasEmpty = true;
        if (!reverse_tether::restoreAndroidGlobalProxy(adbExecutable, deviceSerial, emptySnapshot, errorMessage))
        {
            std::cerr << "Warning: " << errorMessage << "\n";
        }
        if (!reverse_tether::removeReverseTunnel(adbExecutable, deviceSerial, tunnelPort, errorMessage))
        {
            std::cerr << "Warning: " << errorMessage << "\n";
        }
        std::cout << "Restored global http_proxy and removed tcp:" << tunnelPort << " reverse tunnel on " << deviceSerial << ".\n";
        return 0;
    }
    reverse_tether::AndroidProxySnapshot baselineSnapshot;
    if (!reverse_tether::captureAndroidProxySnapshot(adbExecutable, deviceSerial, baselineSnapshot, errorMessage))
    {
        std::cerr << "Error: " << errorMessage << "\n";
        return 1;
    }
    reverse_tether::TunnelServer tunnelServer;
    if (!tunnelServer.start(tunnelPort, errorMessage))
    {
        std::cerr << "Error: " << errorMessage << "\n";
        return 1;
    }
    if (!reverse_tether::setupReverseTunnel(adbExecutable, deviceSerial, tunnelPort, errorMessage))
    {
        std::cerr << "Error: " << errorMessage << "\n";
        tunnelServer.requestStop();
        tunnelServer.waitForStop();
        return 1;
    }
    bool proxyModified = false;
    if (applyGlobalProxy)
    {
        if (!reverse_tether::applyAndroidGlobalProxy(adbExecutable, deviceSerial, tunnelPort, errorMessage))
        {
            std::cerr << "Error: " << errorMessage << "\n";
            std::string cleanupError;
            reverse_tether::removeReverseTunnel(adbExecutable, deviceSerial, tunnelPort, cleanupError);
            tunnelServer.requestStop();
            tunnelServer.waitForStop();
            return 1;
        }
        proxyModified = true;
    }
    SetConsoleCtrlHandler(&handleConsoleControl, TRUE);
    std::cout << "WinUSB-ReverseTether active.\n"
              << "  Device serial    : " << deviceSerial << "\n"
              << "  PC tunnel bind   : 127.0.0.1:" << tunnelPort << "\n"
              << "  USB reverse map  : tcp:" << tunnelPort << " -> tcp:" << tunnelPort << "\n"
              << "  HTTP / SOCKS5    : enabled on 127.0.0.1:" << tunnelPort << " (phone side)\n"
              << "  Global http_proxy: " << (proxyModified ? ("127.0.0.1:" + std::to_string((unsigned int)tunnelPort)) : "unchanged (--no-global-proxy)") << "\n"
              << "Press Ctrl+C to stop and restore phone network settings.\n" << std::flush;
    while (InterlockedCompareExchange(&globalStopRequested, 0, 0) == 0)
    {
        Sleep(200);
    }
    std::cout << "\nStopping reverse tethering session...\n";
    if (proxyModified)
    {
        std::string restoreError;
        if (!reverse_tether::restoreAndroidGlobalProxy(adbExecutable, deviceSerial, baselineSnapshot, restoreError))
        {
            std::cerr << "Warning: " << restoreError << "\n";
        }
    }
    std::string removeError;
    if (!reverse_tether::removeReverseTunnel(adbExecutable, deviceSerial, tunnelPort, removeError))
    {
        std::cerr << "Warning: " << removeError << "\n";
    }
    tunnelServer.requestStop();
    tunnelServer.waitForStop();
    reverse_tether::TunnelStatistics statistics = tunnelServer.getStatistics();
    std::cout << "Session stopped.\n"
              << "  Total connections : " << statistics.totalConnections << "\n"
              << "  Bytes phone -> PC : " << statistics.bytesFromPhone << "\n"
              << "  Bytes PC -> phone : " << statistics.bytesFromNetwork << "\n";
    return 0;
}

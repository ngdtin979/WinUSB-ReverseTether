#ifndef REVERSE_TETHER_ADB_BRIDGE_HPP
#define REVERSE_TETHER_ADB_BRIDGE_HPP
#include <cstdint>
#include <string>
#include <vector>
namespace reverse_tether
{
struct AdbCommandResult
{
    int exitCode;
    std::string output;
};
struct AdbDeviceEntry
{
    std::string serial;
    std::string state;
};
struct AndroidProxySnapshot
{
    bool captured;
    bool wasEmpty;
    std::string originalValue;
};
std::string quoteWindowsArgument(const std::string &argument);
std::vector<AdbDeviceEntry> parseAdbDevicesOutput(const std::string &rawOutput);
std::string resolveAdbExecutablePath(const std::string &requestedPath);
bool runAdbCommand(const std::string &adbExecutable, const std::vector<std::string> &arguments, AdbCommandResult &commandResult, std::string &errorMessage);
bool resolveAuthorizedDeviceSerial(const std::string &adbExecutable, const std::string &requestedSerial, std::string &resolvedSerial, std::string &errorMessage);
bool setupReverseTunnel(const std::string &adbExecutable, const std::string &deviceSerial, uint16_t tunnelPort, std::string &errorMessage);
bool removeReverseTunnel(const std::string &adbExecutable, const std::string &deviceSerial, uint16_t tunnelPort, std::string &errorMessage);
bool queryReverseTunnelStatus(const std::string &adbExecutable, const std::string &deviceSerial, std::string &reverseListOutput, std::string &errorMessage);
bool captureAndroidProxySnapshot(const std::string &adbExecutable, const std::string &deviceSerial, AndroidProxySnapshot &snapshot, std::string &errorMessage);
bool applyAndroidGlobalProxy(const std::string &adbExecutable, const std::string &deviceSerial, uint16_t tunnelPort, std::string &errorMessage);
bool restoreAndroidGlobalProxy(const std::string &adbExecutable, const std::string &deviceSerial, const AndroidProxySnapshot &snapshot, std::string &errorMessage);
}
#endif

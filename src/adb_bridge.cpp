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
#include <windows.h>
#include <cctype>
#include <cstring>
#include <sstream>
namespace reverse_tether
{
namespace
{
std::string trimLine(const std::string &text)
{
    size_t startIndex = 0;
    while (startIndex < text.size() && std::isspace((unsigned char)text[startIndex]) != 0)
    {
        ++startIndex;
    }
    size_t endIndex = text.size();
    while (endIndex > startIndex && std::isspace((unsigned char)text[endIndex - 1]) != 0)
    {
        --endIndex;
    }
    return text.substr(startIndex, endIndex - startIndex);
}
bool isExistingRegularFile(const std::string &candidatePath)
{
    if (candidatePath.empty())
    {
        return false;
    }
    DWORD attributes = GetFileAttributesA(candidatePath.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}
std::string readEnvironmentVariableString(const char *variableName)
{
    char buffer[MAX_PATH];
    DWORD copiedLength = GetEnvironmentVariableA(variableName, buffer, (DWORD)sizeof(buffer));
    if (copiedLength == 0 || copiedLength >= (DWORD)sizeof(buffer))
    {
        return "";
    }
    return std::string(buffer, (size_t)copiedLength);
}
}
std::string quoteWindowsArgument(const std::string &argument)
{
    if (!argument.empty() && argument.find_first_of(" \t\n\v\"") == std::string::npos)
    {
        return argument;
    }
    std::string quoted = "\"";
    for (size_t index = 0; index < argument.size(); ++index)
    {
        size_t backslashCount = 0;
        while (index < argument.size() && argument[index] == '\\')
        {
            ++backslashCount;
            ++index;
        }
        if (index == argument.size())
        {
            quoted.append(backslashCount * 2, '\\');
            break;
        }
        if (argument[index] == '"')
        {
            quoted.append(backslashCount * 2 + 1, '\\');
            quoted.push_back('"');
        }
        else
        {
            quoted.append(backslashCount, '\\');
            quoted.push_back(argument[index]);
        }
    }
    quoted.push_back('"');
    return quoted;
}
std::vector<AdbDeviceEntry> parseAdbDevicesOutput(const std::string &rawOutput)
{
    std::vector<AdbDeviceEntry> devices;
    std::istringstream stream(rawOutput);
    std::string line;
    while (std::getline(stream, line))
    {
        std::string trimmed = trimLine(line);
        if (trimmed.empty() || trimmed.compare(0, 4, "List") == 0 || trimmed[0] == '*')
        {
            continue;
        }
        std::istringstream lineStream(trimmed);
        std::string serial;
        std::string state;
        if (lineStream >> serial >> state)
        {
            AdbDeviceEntry entry;
            entry.serial = serial;
            entry.state = state;
            devices.push_back(entry);
        }
    }
    return devices;
}
std::string resolveAdbExecutablePath(const std::string &requestedPath)
{
    if (!requestedPath.empty())
    {
        return requestedPath;
    }
    char resolvedBuffer[MAX_PATH];
    DWORD foundLength = SearchPathA(nullptr, "adb.exe", nullptr, MAX_PATH, resolvedBuffer, nullptr);
    if (foundLength > 0 && foundLength < MAX_PATH)
    {
        return std::string(resolvedBuffer);
    }
    char modulePath[MAX_PATH];
    DWORD moduleLength = GetModuleFileNameA(nullptr, modulePath, (DWORD)sizeof(modulePath));
    if (moduleLength > 0 && moduleLength < (DWORD)sizeof(modulePath))
    {
        std::string executablePath(modulePath, (size_t)moduleLength);
        size_t separatorIndex = executablePath.find_last_of("\\/");
        if (separatorIndex != std::string::npos)
        {
            std::string siblingAdb = executablePath.substr(0, separatorIndex + 1) + "adb.exe";
            if (isExistingRegularFile(siblingAdb))
            {
                return siblingAdb;
            }
        }
    }
    const char *sdkEnvironmentVariables[2] = {"ANDROID_HOME", "ANDROID_SDK_ROOT"};
    for (size_t index = 0; index < 2; ++index)
    {
        std::string sdkRoot = readEnvironmentVariableString(sdkEnvironmentVariables[index]);
        if (!sdkRoot.empty())
        {
            std::string candidatePath = sdkRoot + "\\platform-tools\\adb.exe";
            if (isExistingRegularFile(candidatePath))
            {
                return candidatePath;
            }
        }
    }
    std::string localAppData = readEnvironmentVariableString("LOCALAPPDATA");
    if (!localAppData.empty())
    {
        std::string defaultSdkAdb = localAppData + "\\Android\\Sdk\\platform-tools\\adb.exe";
        if (isExistingRegularFile(defaultSdkAdb))
        {
            return defaultSdkAdb;
        }
    }
    const std::string legacyFallback = "C:\\tools\\scrcpy\\adb.exe";
    if (isExistingRegularFile(legacyFallback))
    {
        return legacyFallback;
    }
    return "adb.exe";
}
bool runAdbCommand(const std::string &adbExecutable, const std::vector<std::string> &arguments, AdbCommandResult &commandResult, std::string &errorMessage)
{
    commandResult.exitCode = -1;
    commandResult.output.clear();
    SECURITY_ATTRIBUTES securityAttributes;
    std::memset(&securityAttributes, 0, sizeof(securityAttributes));
    securityAttributes.nLength = sizeof(SECURITY_ATTRIBUTES);
    securityAttributes.bInheritHandle = TRUE;
    HANDLE pipeReadHandle = nullptr;
    HANDLE pipeWriteHandle = nullptr;
    if (CreatePipe(&pipeReadHandle, &pipeWriteHandle, &securityAttributes, 0) == FALSE)
    {
        errorMessage = "Failed to create pipe for adb command.";
        return false;
    }
    if (SetHandleInformation(pipeReadHandle, HANDLE_FLAG_INHERIT, 0) == FALSE)
    {
        CloseHandle(pipeReadHandle);
        CloseHandle(pipeWriteHandle);
        errorMessage = "Failed to configure pipe handle inheritance.";
        return false;
    }
    std::string commandLine = quoteWindowsArgument(adbExecutable);
    for (size_t index = 0; index < arguments.size(); ++index)
    {
        commandLine.push_back(' ');
        commandLine += quoteWindowsArgument(arguments[index]);
    }
    std::vector<char> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back('\0');
    STARTUPINFOA startupInformation;
    std::memset(&startupInformation, 0, sizeof(startupInformation));
    startupInformation.cb = sizeof(STARTUPINFOA);
    startupInformation.dwFlags = STARTF_USESTDHANDLES;
    startupInformation.hStdOutput = pipeWriteHandle;
    startupInformation.hStdError = pipeWriteHandle;
    startupInformation.hStdInput = nullptr;
    PROCESS_INFORMATION processInformation;
    std::memset(&processInformation, 0, sizeof(processInformation));
    BOOL created = CreateProcessA(nullptr, &mutableCommandLine[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startupInformation, &processInformation);
    CloseHandle(pipeWriteHandle);
    if (created == FALSE)
    {
        DWORD winError = GetLastError();
        CloseHandle(pipeReadHandle);
        std::ostringstream stream;
        stream << "Failed to launch adb executable '" << adbExecutable << "' (Win32 error " << winError << ").";
        errorMessage = stream.str();
        return false;
    }
    char readBuffer[4096];
    DWORD bytesRead = 0;
    while (ReadFile(pipeReadHandle, readBuffer, sizeof(readBuffer), &bytesRead, nullptr) != FALSE && bytesRead > 0)
    {
        commandResult.output.append(readBuffer, (size_t)bytesRead);
    }
    CloseHandle(pipeReadHandle);
    WaitForSingleObject(processInformation.hProcess, 15000);
    DWORD rawExitCode = 1;
    GetExitCodeProcess(processInformation.hProcess, &rawExitCode);
    commandResult.exitCode = (int)rawExitCode;
    CloseHandle(processInformation.hThread);
    CloseHandle(processInformation.hProcess);
    return true;
}
bool resolveAuthorizedDeviceSerial(const std::string &adbExecutable, const std::string &requestedSerial, std::string &resolvedSerial, std::string &errorMessage)
{
    AdbCommandResult result;
    if (!runAdbCommand(adbExecutable, {"devices"}, result, errorMessage))
    {
        return false;
    }
    if (result.exitCode != 0)
    {
        errorMessage = "adb devices failed: " + trimLine(result.output);
        return false;
    }
    std::vector<AdbDeviceEntry> devices = parseAdbDevicesOutput(result.output);
    if (devices.empty())
    {
        errorMessage = "No Android device detected. Connect USB cable and enable USB debugging.";
        return false;
    }
    if (!requestedSerial.empty())
    {
        for (size_t index = 0; index < devices.size(); ++index)
        {
            if (devices[index].serial == requestedSerial)
            {
                if (devices[index].state != "device")
                {
                    errorMessage = "Device '" + requestedSerial + "' is in state '" + devices[index].state + "' instead of 'device'.";
                    return false;
                }
                resolvedSerial = devices[index].serial;
                return true;
            }
        }
        errorMessage = "Requested device serial '" + requestedSerial + "' was not found.";
        return false;
    }
    std::vector<std::string> authorizedSerials;
    for (size_t index = 0; index < devices.size(); ++index)
    {
        if (devices[index].state == "device")
        {
            authorizedSerials.push_back(devices[index].serial);
        }
    }
    if (authorizedSerials.empty())
    {
        errorMessage = "No authorized ADB device found (first device state: '" + devices[0].state + "'). Accept the USB debugging dialog on the phone.";
        return false;
    }
    if (authorizedSerials.size() > 1)
    {
        errorMessage = "Multiple authorized ADB devices connected. Specify one explicitly with --serial.";
        return false;
    }
    resolvedSerial = authorizedSerials[0];
    return true;
}
bool setupReverseTunnel(const std::string &adbExecutable, const std::string &deviceSerial, uint16_t tunnelPort, std::string &errorMessage)
{
    std::string portSpec = "tcp:" + std::to_string((unsigned int)tunnelPort);
    AdbCommandResult result;
    if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "reverse", portSpec, portSpec}, result, errorMessage))
    {
        return false;
    }
    if (result.exitCode != 0)
    {
        errorMessage = "Failed to create adb reverse tunnel: " + trimLine(result.output);
        return false;
    }
    return true;
}
bool removeReverseTunnel(const std::string &adbExecutable, const std::string &deviceSerial, uint16_t tunnelPort, std::string &errorMessage)
{
    std::string portSpec = "tcp:" + std::to_string((unsigned int)tunnelPort);
    AdbCommandResult result;
    if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "reverse", "--remove", portSpec}, result, errorMessage))
    {
        return false;
    }
    if (result.exitCode != 0)
    {
        errorMessage = "Failed to remove adb reverse tunnel: " + trimLine(result.output);
        return false;
    }
    return true;
}
bool queryReverseTunnelStatus(const std::string &adbExecutable, const std::string &deviceSerial, std::string &reverseListOutput, std::string &errorMessage)
{
    AdbCommandResult result;
    if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "reverse", "--list"}, result, errorMessage))
    {
        return false;
    }
    if (result.exitCode != 0)
    {
        errorMessage = "Failed to query adb reverse --list: " + trimLine(result.output);
        return false;
    }
    reverseListOutput = trimLine(result.output);
    return true;
}
bool captureAndroidProxySnapshot(const std::string &adbExecutable, const std::string &deviceSerial, AndroidProxySnapshot &snapshot, std::string &errorMessage)
{
    snapshot.captured = false;
    snapshot.wasEmpty = true;
    snapshot.originalValue.clear();
    AdbCommandResult result;
    if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "shell", "settings", "get", "global", "http_proxy"}, result, errorMessage))
    {
        return false;
    }
    if (result.exitCode != 0)
    {
        errorMessage = "Failed to read global http_proxy setting: " + trimLine(result.output);
        return false;
    }
    std::string value = trimLine(result.output);
    snapshot.captured = true;
    if (value.empty() || value == "null" || value == ":0")
    {
        snapshot.wasEmpty = true;
    }
    else
    {
        snapshot.wasEmpty = false;
        snapshot.originalValue = value;
    }
    return true;
}
bool applyAndroidGlobalProxy(const std::string &adbExecutable, const std::string &deviceSerial, uint16_t tunnelPort, std::string &errorMessage)
{
    std::string proxyEndpoint = "127.0.0.1:" + std::to_string((unsigned int)tunnelPort);
    AdbCommandResult result;
    if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "shell", "settings", "put", "global", "http_proxy", proxyEndpoint}, result, errorMessage))
    {
        return false;
    }
    if (result.exitCode != 0)
    {
        errorMessage = "Failed to apply global http_proxy: " + trimLine(result.output);
        return false;
    }
    return true;
}
bool restoreAndroidGlobalProxy(const std::string &adbExecutable, const std::string &deviceSerial, const AndroidProxySnapshot &snapshot, std::string &errorMessage)
{
    if (!snapshot.captured || snapshot.wasEmpty)
    {
        AdbCommandResult resetResult;
        if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "shell", "settings", "put", "global", "http_proxy", ":0"}, resetResult, errorMessage))
        {
            return false;
        }
        if (resetResult.exitCode != 0)
        {
            errorMessage = "Failed to clear active http_proxy cache: " + trimLine(resetResult.output);
            return false;
        }
        AdbCommandResult deleteResult;
        if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "shell", "settings", "delete", "global", "http_proxy"}, deleteResult, errorMessage))
        {
            return false;
        }
        if (deleteResult.exitCode != 0)
        {
            errorMessage = "Failed to delete global http_proxy setting: " + trimLine(deleteResult.output);
            return false;
        }
        return true;
    }
    AdbCommandResult restoreResult;
    if (!runAdbCommand(adbExecutable, {"-s", deviceSerial, "shell", "settings", "put", "global", "http_proxy", snapshot.originalValue}, restoreResult, errorMessage))
    {
        return false;
    }
    if (restoreResult.exitCode != 0)
    {
        errorMessage = "Failed to restore previous http_proxy: " + trimLine(restoreResult.output);
        return false;
    }
    return true;
}
}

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
#include "protocol_parser.hpp"
#include "tunnel_server.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
namespace
{
void assertCondition(bool condition, const char *description)
{
    if (!condition)
    {
        std::cerr << "FAILED: " << description << "\n";
        std::exit(1);
    }
}
struct LocalBackendServer
{
    SOCKET listenSocket;
    HANDLE workerThreadHandle;
    uint16_t boundPort;
    volatile LONG stopRequested;
};
DWORD WINAPI runLocalBackendThread(void *parameter)
{
    LocalBackendServer *backend = (LocalBackendServer *)parameter;
    while (InterlockedCompareExchange(&backend->stopRequested, 0, 0) == 0)
    {
        SOCKET acceptedSocket = accept(backend->listenSocket, nullptr, nullptr);
        if (acceptedSocket == INVALID_SOCKET)
        {
            break;
        }
        char receiveBuffer[2048];
        int receivedBytes = recv(acceptedSocket, receiveBuffer, (int)sizeof(receiveBuffer), 0);
        if (receivedBytes > 0)
        {
            std::string requestText(receiveBuffer, (size_t)receivedBytes);
            if (requestText.compare(0, 4, "GET ") == 0)
            {
                const std::string httpResponse = "HTTP/1.1 200 OK\r\nContent-Length: 16\r\nConnection: close\r\n\r\nLOOPBACK_HTTP_OK";
                send(acceptedSocket, httpResponse.data(), (int)httpResponse.size(), 0);
            }
            else
            {
                send(acceptedSocket, requestText.data(), (int)requestText.size(), 0);
            }
        }
        closesocket(acceptedSocket);
    }
    return 0;
}
bool startLocalBackendServer(LocalBackendServer &backend)
{
    std::memset(&backend, 0, sizeof(backend));
    backend.listenSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (backend.listenSocket == INVALID_SOCKET)
    {
        return false;
    }
    struct sockaddr_in bindAddress;
    std::memset(&bindAddress, 0, sizeof(bindAddress));
    bindAddress.sin_family = AF_INET;
    bindAddress.sin_port = 0;
    inet_pton(AF_INET, "127.0.0.1", &bindAddress.sin_addr);
    if (bind(backend.listenSocket, (struct sockaddr *)&bindAddress, (int)sizeof(bindAddress)) == SOCKET_ERROR)
    {
        closesocket(backend.listenSocket);
        return false;
    }
    struct sockaddr_in actualAddress;
    std::memset(&actualAddress, 0, sizeof(actualAddress));
    int addressLength = (int)sizeof(actualAddress);
    if (getsockname(backend.listenSocket, (struct sockaddr *)&actualAddress, &addressLength) != 0)
    {
        closesocket(backend.listenSocket);
        return false;
    }
    backend.boundPort = ntohs(actualAddress.sin_port);
    if (listen(backend.listenSocket, 16) == SOCKET_ERROR)
    {
        closesocket(backend.listenSocket);
        return false;
    }
    backend.workerThreadHandle = CreateThread(nullptr, 0, &runLocalBackendThread, (void *)&backend, 0, nullptr);
    if (backend.workerThreadHandle == nullptr)
    {
        closesocket(backend.listenSocket);
        return false;
    }
    return true;
}
void stopLocalBackendServer(LocalBackendServer &backend)
{
    InterlockedExchange(&backend.stopRequested, 1);
    if (backend.listenSocket != INVALID_SOCKET)
    {
        closesocket(backend.listenSocket);
        backend.listenSocket = INVALID_SOCKET;
    }
    if (backend.workerThreadHandle != nullptr)
    {
        WaitForSingleObject(backend.workerThreadHandle, INFINITE);
        CloseHandle(backend.workerThreadHandle);
        backend.workerThreadHandle = nullptr;
    }
}
SOCKET connectLoopbackClient(uint16_t targetPort)
{
    SOCKET clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (clientSocket == INVALID_SOCKET)
    {
        return INVALID_SOCKET;
    }
    struct sockaddr_in targetAddress;
    std::memset(&targetAddress, 0, sizeof(targetAddress));
    targetAddress.sin_family = AF_INET;
    targetAddress.sin_port = htons(targetPort);
    inet_pton(AF_INET, "127.0.0.1", &targetAddress.sin_addr);
    if (connect(clientSocket, (struct sockaddr *)&targetAddress, (int)sizeof(targetAddress)) != 0)
    {
        closesocket(clientSocket);
        return INVALID_SOCKET;
    }
    return clientSocket;
}
std::string receiveAllUntilClose(SOCKET clientSocket)
{
    std::string response;
    char buffer[2048];
    int receivedBytes = 0;
    while ((receivedBytes = recv(clientSocket, buffer, (int)sizeof(buffer), 0)) > 0)
    {
        response.append(buffer, (size_t)receivedBytes);
    }
    return response;
}
void testProtocolParsers()
{
    std::string host;
    uint16_t port = 0;
    assertCondition(reverse_tether::parseHostAndPort("example.com:8443", 443, host, port), "parseHostAndPort domain+port");
    assertCondition(host == "example.com" && port == 8443, "parseHostAndPort domain+port values");
    assertCondition(reverse_tether::parseHostAndPort("[2001:db8::1]:9000", 443, host, port), "parseHostAndPort IPv6 bracket");
    assertCondition(host == "2001:db8::1" && port == 9000, "parseHostAndPort IPv6 values");
    assertCondition(!reverse_tether::parseHostAndPort("bad host:80", 80, host, port), "parseHostAndPort rejects whitespace");
    assertCondition(!reverse_tether::parseHostAndPort("example.com:70000", 80, host, port), "parseHostAndPort rejects out-of-range port");
    reverse_tether::HttpProxyRequest connectRequest;
    assertCondition(reverse_tether::parseHttpProxyRequest("CONNECT github.com:443 HTTP/1.1\r\nHost: github.com:443\r\n\r\n", "", connectRequest), "parseHttpProxyRequest CONNECT");
    assertCondition(connectRequest.protocol == reverse_tether::RequestProtocol::HttpConnect, "CONNECT protocol type");
    assertCondition(connectRequest.targetHost == "github.com" && connectRequest.targetPort == 443, "CONNECT target host/port");
    reverse_tether::HttpProxyRequest forwardRequest;
    assertCondition(reverse_tether::parseHttpProxyRequest("GET http://example.org:8080/api/ping?ok=1 HTTP/1.1\r\nHost: example.org:8080\r\nProxy-Connection: keep-alive\r\nUser-Agent: Test\r\n\r\n", "", forwardRequest), "parseHttpProxyRequest forward GET");
    assertCondition(forwardRequest.protocol == reverse_tether::RequestProtocol::HttpForward, "Forward protocol type");
    assertCondition(forwardRequest.targetHost == "example.org" && forwardRequest.targetPort == 8080, "Forward target host/port");
    assertCondition(forwardRequest.rewrittenRequest.find("GET /api/ping?ok=1 HTTP/1.1\r\n") == 0, "Forward origin URI rewrite");
    assertCondition(forwardRequest.rewrittenRequest.find("Proxy-Connection") == std::string::npos, "Forward strips Proxy-Connection");
    assertCondition(forwardRequest.rewrittenRequest.find("Connection: close\r\n") != std::string::npos, "Forward adds Connection: close");
    reverse_tether::HttpProxyRequest queryOnlyRequest;
    assertCondition(reverse_tether::parseHttpProxyRequest("GET http://example.com?check=1 HTTP/1.1\r\nHost: example.com\r\n\r\n", "", queryOnlyRequest), "parseHttpProxyRequest query-only URI");
    assertCondition(queryOnlyRequest.targetHost == "example.com" && queryOnlyRequest.targetPort == 80, "Query-only target host/port");
    assertCondition(queryOnlyRequest.rewrittenRequest.find("GET /?check=1 HTTP/1.1\r\n") == 0, "Query-only origin URI rewrite");
    const uint8_t socksIpv4Frame[10] = {0x05, 0x01, 0x00, 0x01, 127, 0, 0, 1, 0x1F, 0x90};
    reverse_tether::SocksFiveConnectRequest socksRequest;
    size_t consumedBytes = 0;
    assertCondition(reverse_tether::parseSocksFiveConnectFrame(socksIpv4Frame, sizeof(socksIpv4Frame), socksRequest, consumedBytes), "parseSocksFiveConnectFrame IPv4");
    assertCondition(socksRequest.targetHost == "127.0.0.1" && socksRequest.targetPort == 8080 && consumedBytes == 10, "SOCKS5 IPv4 values");
    const uint8_t socksDomainFrame[16] = {0x05, 0x01, 0x00, 0x03, 9, 'l', 'o', 'c', 'a', 'l', 'h', 'o', 's', 't', 0x01, 0xBB};
    assertCondition(reverse_tether::parseSocksFiveConnectFrame(socksDomainFrame, sizeof(socksDomainFrame), socksRequest, consumedBytes), "parseSocksFiveConnectFrame domain");
    assertCondition(socksRequest.targetHost == "localhost" && socksRequest.targetPort == 443 && consumedBytes == 16, "SOCKS5 domain values");
    const uint8_t socksIpv6Frame[22] = {0x05, 0x01, 0x00, 0x04, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0x01, 0xBB};
    assertCondition(reverse_tether::parseSocksFiveConnectFrame(socksIpv6Frame, sizeof(socksIpv6Frame), socksRequest, consumedBytes), "parseSocksFiveConnectFrame IPv6");
    assertCondition(socksRequest.targetHost == "0000:0000:0000:0000:0000:0000:0000:0001" && socksRequest.targetPort == 443 && consumedBytes == 22, "SOCKS5 IPv6 values");
    const uint8_t socksUnsupportedAtypFrame[10] = {0x05, 0x01, 0x00, 0x09, 0, 0, 0, 0, 0x00, 0x50};
    assertCondition(!reverse_tether::parseSocksFiveConnectFrame(socksUnsupportedAtypFrame, sizeof(socksUnsupportedAtypFrame), socksRequest, consumedBytes), "parseSocksFiveConnectFrame rejects unsupported ATYP");
    const uint8_t socksZeroPortFrame[10] = {0x05, 0x01, 0x00, 0x01, 127, 0, 0, 1, 0x00, 0x00};
    assertCondition(!reverse_tether::parseSocksFiveConnectFrame(socksZeroPortFrame, sizeof(socksZeroPortFrame), socksRequest, consumedBytes), "parseSocksFiveConnectFrame rejects zero port");
    const uint8_t socksEmptyDomainFrame[7] = {0x05, 0x01, 0x00, 0x03, 0x00, 0x00, 0x50};
    assertCondition(!reverse_tether::parseSocksFiveConnectFrame(socksEmptyDomainFrame, sizeof(socksEmptyDomainFrame), socksRequest, consumedBytes), "parseSocksFiveConnectFrame rejects empty domain");
    std::vector<reverse_tether::AdbDeviceEntry> devices = reverse_tether::parseAdbDevicesOutput("List of devices attached\nSERIAL1\tdevice\nSERIAL2\tunauthorized\n");
    assertCondition(devices.size() == 2 && devices[0].serial == "SERIAL1" && devices[0].state == "device" && devices[1].state == "unauthorized", "parseAdbDevicesOutput");
    assertCondition(reverse_tether::quoteWindowsArgument("plain_arg") == "plain_arg", "quoteWindowsArgument plain");
    assertCondition(reverse_tether::quoteWindowsArgument("path with space") == "\"path with space\"", "quoteWindowsArgument space");
    std::cout << "PASS: testProtocolParsers\n";
}
void testLoopbackTunnelIntegration()
{
    WSADATA winsockData;
    std::memset(&winsockData, 0, sizeof(winsockData));
    assertCondition(WSAStartup(MAKEWORD(2, 2), &winsockData) == 0, "WSAStartup in test");
    LocalBackendServer backend;
    assertCondition(startLocalBackendServer(backend), "startLocalBackendServer");
    reverse_tether::TunnelServer tunnelServer;
    std::string errorMessage;
    assertCondition(tunnelServer.start(0, errorMessage), "TunnelServer::start ephemeral port");
    uint16_t tunnelPort = tunnelServer.getBoundPort();
    assertCondition(tunnelPort > 0, "TunnelServer bound ephemeral port > 0");
    {
        SOCKET clientSocket = connectLoopbackClient(tunnelPort);
        assertCondition(clientSocket != INVALID_SOCKET, "connect HTTP forward client");
        std::string request = "GET http://127.0.0.1:" + std::to_string((unsigned int)backend.boundPort) + "/check HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string((unsigned int)backend.boundPort) + "\r\n\r\n";
        assertCondition(send(clientSocket, request.data(), (int)request.size(), 0) == (int)request.size(), "send HTTP forward request");
        std::string response = receiveAllUntilClose(clientSocket);
        closesocket(clientSocket);
        assertCondition(response.find("LOOPBACK_HTTP_OK") != std::string::npos, "HTTP forward response body");
    }
    {
        SOCKET clientSocket = connectLoopbackClient(tunnelPort);
        assertCondition(clientSocket != INVALID_SOCKET, "connect HTTP CONNECT client");
        std::string connectLine = "CONNECT 127.0.0.1:" + std::to_string((unsigned int)backend.boundPort) + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string((unsigned int)backend.boundPort) + "\r\n\r\n";
        assertCondition(send(clientSocket, connectLine.data(), (int)connectLine.size(), 0) == (int)connectLine.size(), "send HTTP CONNECT request");
        char replyBuffer[256];
        int replyBytes = recv(clientSocket, replyBuffer, (int)sizeof(replyBuffer), 0);
        assertCondition(replyBytes > 0 && std::string(replyBuffer, (size_t)replyBytes).find("200 Connection Established") != std::string::npos, "HTTP CONNECT 200 Established");
        const std::string payload = "ECHO_VIA_CONNECT";
        assertCondition(send(clientSocket, payload.data(), (int)payload.size(), 0) == (int)payload.size(), "send CONNECT payload");
        std::string echoed = receiveAllUntilClose(clientSocket);
        closesocket(clientSocket);
        assertCondition(echoed == payload, "HTTP CONNECT echoed payload");
    }
    {
        SOCKET clientSocket = connectLoopbackClient(tunnelPort);
        assertCondition(clientSocket != INVALID_SOCKET, "connect SOCKS5 IPv4 client");
        const uint8_t greeting[3] = {0x05, 0x01, 0x00};
        assertCondition(send(clientSocket, (const char *)greeting, 3, 0) == 3, "send SOCKS5 greeting");
        uint8_t greetingReply[2] = {0, 0};
        assertCondition(recv(clientSocket, (char *)greetingReply, 2, 0) == 2 && greetingReply[0] == 0x05 && greetingReply[1] == 0x00, "SOCKS5 greeting reply");
        uint8_t requestFrame[10] = {0x05, 0x01, 0x00, 0x01, 127, 0, 0, 1, (uint8_t)(backend.boundPort >> 8), (uint8_t)(backend.boundPort & 0xFF)};
        assertCondition(send(clientSocket, (const char *)requestFrame, 10, 0) == 10, "send SOCKS5 IPv4 CONNECT");
        uint8_t connectReply[10];
        assertCondition(recv(clientSocket, (char *)connectReply, 10, 0) == 10 && connectReply[0] == 0x05 && connectReply[1] == 0x00, "SOCKS5 IPv4 reply");
        const std::string payload = "ECHO_VIA_SOCKS5_IPV4";
        assertCondition(send(clientSocket, payload.data(), (int)payload.size(), 0) == (int)payload.size(), "send SOCKS5 IPv4 payload");
        std::string echoed = receiveAllUntilClose(clientSocket);
        closesocket(clientSocket);
        assertCondition(echoed == payload, "SOCKS5 IPv4 echoed payload");
    }
    {
        SOCKET clientSocket = connectLoopbackClient(tunnelPort);
        assertCondition(clientSocket != INVALID_SOCKET, "connect SOCKS5 domain client");
        const uint8_t greeting[3] = {0x05, 0x01, 0x00};
        assertCondition(send(clientSocket, (const char *)greeting, 3, 0) == 3, "send SOCKS5 domain greeting");
        uint8_t greetingReply[2] = {0, 0};
        assertCondition(recv(clientSocket, (char *)greetingReply, 2, 0) == 2 && greetingReply[1] == 0x00, "SOCKS5 domain greeting reply");
        const std::string targetName = "localhost";
        std::vector<uint8_t> requestFrame;
        requestFrame.push_back(0x05);
        requestFrame.push_back(0x01);
        requestFrame.push_back(0x00);
        requestFrame.push_back(0x03);
        requestFrame.push_back((uint8_t)targetName.size());
        for (size_t index = 0; index < targetName.size(); ++index)
        {
            requestFrame.push_back((uint8_t)targetName[index]);
        }
        requestFrame.push_back((uint8_t)(backend.boundPort >> 8));
        requestFrame.push_back((uint8_t)(backend.boundPort & 0xFF));
        assertCondition(send(clientSocket, (const char *)&requestFrame[0], (int)requestFrame.size(), 0) == (int)requestFrame.size(), "send SOCKS5 domain CONNECT");
        uint8_t connectReply[10];
        assertCondition(recv(clientSocket, (char *)connectReply, 10, 0) == 10 && connectReply[0] == 0x05 && connectReply[1] == 0x00, "SOCKS5 domain reply");
        const std::string payload = "ECHO_VIA_SOCKS5_DOMAIN";
        assertCondition(send(clientSocket, payload.data(), (int)payload.size(), 0) == (int)payload.size(), "send SOCKS5 domain payload");
        std::string echoed = receiveAllUntilClose(clientSocket);
        closesocket(clientSocket);
        assertCondition(echoed == payload, "SOCKS5 domain echoed payload");
    }
    {
        SOCKET clientSocket = connectLoopbackClient(tunnelPort);
        assertCondition(clientSocket != INVALID_SOCKET, "connect SOCKS5 unsupported ATYP client");
        const uint8_t greeting[3] = {0x05, 0x01, 0x00};
        assertCondition(send(clientSocket, (const char *)greeting, 3, 0) == 3, "send SOCKS5 unsupported ATYP greeting");
        uint8_t greetingReply[2] = {0, 0};
        assertCondition(recv(clientSocket, (char *)greetingReply, 2, 0) == 2 && greetingReply[1] == 0x00, "SOCKS5 unsupported ATYP greeting reply");
        const uint8_t invalidAddressFrame[10] = {0x05, 0x01, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50};
        ULONGLONG startTick = GetTickCount64();
        assertCondition(send(clientSocket, (const char *)invalidAddressFrame, sizeof(invalidAddressFrame), 0) == (int)sizeof(invalidAddressFrame), "send SOCKS5 unsupported ATYP frame");
        uint8_t errorReply[10];
        std::memset(errorReply, 0, sizeof(errorReply));
        int replyBytes = recv(clientSocket, (char *)errorReply, (int)sizeof(errorReply), 0);
        ULONGLONG elapsedMilliseconds = GetTickCount64() - startTick;
        closesocket(clientSocket);
        assertCondition(replyBytes == 10 && errorReply[0] == 0x05 && errorReply[1] == 0x08, "SOCKS5 unsupported ATYP returns 0x08");
        assertCondition(elapsedMilliseconds < 3000, "SOCKS5 unsupported ATYP responds immediately without timeout");
    }
    tunnelServer.requestStop();
    tunnelServer.waitForStop();
    stopLocalBackendServer(backend);
    reverse_tether::TunnelStatistics statistics = tunnelServer.getStatistics();
    assertCondition(statistics.totalConnections >= 4, "totalConnections >= 4");
    assertCondition(statistics.activeConnections == 0, "activeConnections == 0 after stop");
    assertCondition(statistics.bytesFromPhone > 0 && statistics.bytesFromNetwork > 0, "traffic byte counters > 0");
    WSACleanup();
    std::cout << "PASS: testLoopbackTunnelIntegration\n";
}
}
int main()
{
    testProtocolParsers();
    testLoopbackTunnelIntegration();
    std::cout << "ALL_TESTS_PASSED\n";
    return 0;
}

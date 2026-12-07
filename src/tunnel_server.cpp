#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "tunnel_server.hpp"
#include "protocol_parser.hpp"
#include <cstdio>
#include <cstring>
namespace reverse_tether
{
namespace
{
struct ClientThreadContext
{
    TunnelServer *server;
    SOCKET clientSocket;
};
bool setSocketNonBlocking(SOCKET targetSocket)
{
    u_long nonBlockingMode = 1;
    return ioctlsocket(targetSocket, FIONBIO, &nonBlockingMode) == 0;
}
bool waitSingleSocketEvent(SOCKET targetSocket, short requestedEvents, int timeoutMilliseconds, volatile LONG *stopRequested)
{
    int elapsedMilliseconds = 0;
    while (elapsedMilliseconds < timeoutMilliseconds)
    {
        if (stopRequested != nullptr && InterlockedCompareExchange(stopRequested, 0, 0) != 0)
        {
            return false;
        }
        int stepMilliseconds = timeoutMilliseconds - elapsedMilliseconds;
        if (stepMilliseconds > 250)
        {
            stepMilliseconds = 250;
        }
        WSAPOLLFD pollDescriptor;
        std::memset(&pollDescriptor, 0, sizeof(pollDescriptor));
        pollDescriptor.fd = targetSocket;
        pollDescriptor.events = requestedEvents;
        int pollResult = WSAPoll(&pollDescriptor, 1, stepMilliseconds);
        if (pollResult < 0)
        {
            return false;
        }
        if (pollResult > 0)
        {
            if ((pollDescriptor.revents & (POLLERR | POLLNVAL)) != 0)
            {
                return false;
            }
            if ((pollDescriptor.revents & (requestedEvents | POLLHUP)) != 0)
            {
                return true;
            }
        }
        elapsedMilliseconds += stepMilliseconds;
    }
    return false;
}
bool recvWithTimeout(SOCKET targetSocket, char *buffer, size_t capacity, int timeoutMilliseconds, volatile LONG *stopRequested, int &bytesReceived)
{
    bytesReceived = 0;
    if (!waitSingleSocketEvent(targetSocket, POLLRDNORM, timeoutMilliseconds, stopRequested))
    {
        return false;
    }
    int received = recv(targetSocket, buffer, (int)capacity, 0);
    if (received <= 0)
    {
        return false;
    }
    bytesReceived = received;
    return true;
}
bool connectTcpTarget(const std::string &targetHost, uint16_t targetPort, volatile LONG *stopRequested, SOCKET &connectedSocket)
{
    connectedSocket = INVALID_SOCKET;
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    std::string portText = std::to_string((unsigned int)targetPort);
    struct addrinfo *resolvedList = nullptr;
    if (getaddrinfo(targetHost.c_str(), portText.c_str(), &hints, &resolvedList) != 0 || resolvedList == nullptr)
    {
        return false;
    }
    for (struct addrinfo *candidate = resolvedList; candidate != nullptr; candidate = candidate->ai_next)
    {
        if (stopRequested != nullptr && InterlockedCompareExchange(stopRequested, 0, 0) != 0)
        {
            break;
        }
        SOCKET candidateSocket = socket(candidate->ai_family, candidate->ai_socktype, candidate->ai_protocol);
        if (candidateSocket == INVALID_SOCKET)
        {
            continue;
        }
        if (!setSocketNonBlocking(candidateSocket))
        {
            closesocket(candidateSocket);
            continue;
        }
        int connectResult = connect(candidateSocket, candidate->ai_addr, (int)candidate->ai_addrlen);
        if (connectResult == 0)
        {
            BOOL noDelay = TRUE;
            setsockopt(candidateSocket, IPPROTO_TCP, TCP_NODELAY, (const char *)&noDelay, (int)sizeof(noDelay));
            connectedSocket = candidateSocket;
            freeaddrinfo(resolvedList);
            return true;
        }
        if (WSAGetLastError() == WSAEWOULDBLOCK)
        {
            if (waitSingleSocketEvent(candidateSocket, POLLWRNORM, 5000, stopRequested))
            {
                int socketError = 1;
                int optionLength = (int)sizeof(socketError);
                if (getsockopt(candidateSocket, SOL_SOCKET, SO_ERROR, (char *)&socketError, &optionLength) == 0 && socketError == 0)
                {
                    BOOL noDelay = TRUE;
                    setsockopt(candidateSocket, IPPROTO_TCP, TCP_NODELAY, (const char *)&noDelay, (int)sizeof(noDelay));
                    connectedSocket = candidateSocket;
                    freeaddrinfo(resolvedList);
                    return true;
                }
            }
        }
        closesocket(candidateSocket);
    }
    freeaddrinfo(resolvedList);
    return false;
}
}
TunnelServer::TunnelServer()
    : listenSocket(INVALID_SOCKET),
      acceptThreadHandle(nullptr),
      boundPort(0),
      winsockInitialized(false),
      lockInitialized(false),
      stopRequested(0),
      totalConnections(0),
      activeConnections(0),
      bytesFromPhone(0),
      bytesFromNetwork(0)
{
    InitializeCriticalSection(&workerHandlesLock);
    lockInitialized = true;
}
TunnelServer::~TunnelServer()
{
    requestStop();
    waitForStop();
    if (lockInitialized)
    {
        DeleteCriticalSection(&workerHandlesLock);
        lockInitialized = false;
    }
}
bool TunnelServer::start(uint16_t listenPort, std::string &errorMessage)
{
    if (acceptThreadHandle != nullptr)
    {
        errorMessage = "TunnelServer is already running.";
        return false;
    }
    InterlockedExchange(&stopRequested, 0);
    InterlockedExchange64(&totalConnections, 0);
    InterlockedExchange64(&activeConnections, 0);
    InterlockedExchange64(&bytesFromPhone, 0);
    InterlockedExchange64(&bytesFromNetwork, 0);
    WSADATA winsockData;
    std::memset(&winsockData, 0, sizeof(winsockData));
    if (WSAStartup(MAKEWORD(2, 2), &winsockData) != 0)
    {
        errorMessage = "WSAStartup failed.";
        return false;
    }
    winsockInitialized = true;
    SOCKET serverSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSocket == INVALID_SOCKET)
    {
        errorMessage = "Failed to create TCP listen socket.";
        WSACleanup();
        winsockInitialized = false;
        return false;
    }
    BOOL reuseAddress = TRUE;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuseAddress, (int)sizeof(reuseAddress));
    struct sockaddr_in bindAddress;
    std::memset(&bindAddress, 0, sizeof(bindAddress));
    bindAddress.sin_family = AF_INET;
    bindAddress.sin_port = htons(listenPort);
    inet_pton(AF_INET, "127.0.0.1", &bindAddress.sin_addr);
    if (bind(serverSocket, (struct sockaddr *)&bindAddress, (int)sizeof(bindAddress)) == SOCKET_ERROR)
    {
        errorMessage = "Failed to bind 127.0.0.1:" + std::to_string((unsigned int)listenPort) + " (port may already be in use).";
        closesocket(serverSocket);
        WSACleanup();
        winsockInitialized = false;
        return false;
    }
    struct sockaddr_in actualAddress;
    std::memset(&actualAddress, 0, sizeof(actualAddress));
    int addressLength = (int)sizeof(actualAddress);
    if (getsockname(serverSocket, (struct sockaddr *)&actualAddress, &addressLength) == 0)
    {
        boundPort = ntohs(actualAddress.sin_port);
    }
    else
    {
        boundPort = listenPort;
    }
    if (listen(serverSocket, SOMAXCONN) == SOCKET_ERROR)
    {
        errorMessage = "Failed to listen on TCP socket.";
        closesocket(serverSocket);
        WSACleanup();
        winsockInitialized = false;
        return false;
    }
    listenSocket = serverSocket;
    acceptThreadHandle = CreateThread(nullptr, 0, &TunnelServer::acceptLoopThread, (void *)this, 0, nullptr);
    if (acceptThreadHandle == nullptr)
    {
        errorMessage = "Failed to create accept loop thread.";
        closesocket(listenSocket);
        listenSocket = INVALID_SOCKET;
        WSACleanup();
        winsockInitialized = false;
        return false;
    }
    return true;
}
void TunnelServer::requestStop()
{
    InterlockedExchange(&stopRequested, 1);
    SOCKET socketToClose = INVALID_SOCKET;
    EnterCriticalSection(&workerHandlesLock);
    socketToClose = listenSocket;
    listenSocket = INVALID_SOCKET;
    LeaveCriticalSection(&workerHandlesLock);
    if (socketToClose != INVALID_SOCKET)
    {
        closesocket(socketToClose);
    }
}
void TunnelServer::waitForStop()
{
    if (acceptThreadHandle != nullptr)
    {
        WaitForSingleObject(acceptThreadHandle, INFINITE);
        CloseHandle(acceptThreadHandle);
        acceptThreadHandle = nullptr;
    }
    std::vector<HANDLE> remainingHandles;
    EnterCriticalSection(&workerHandlesLock);
    remainingHandles.swap(workerThreadHandles);
    LeaveCriticalSection(&workerHandlesLock);
    for (size_t index = 0; index < remainingHandles.size(); ++index)
    {
        WaitForSingleObject(remainingHandles[index], INFINITE);
        CloseHandle(remainingHandles[index]);
    }
    if (winsockInitialized)
    {
        WSACleanup();
        winsockInitialized = false;
    }
}
uint16_t TunnelServer::getBoundPort() const
{
    return boundPort;
}
TunnelStatistics TunnelServer::getStatistics()
{
    TunnelStatistics snapshot;
    snapshot.totalConnections = InterlockedCompareExchange64(&totalConnections, 0, 0);
    snapshot.activeConnections = InterlockedCompareExchange64(&activeConnections, 0, 0);
    snapshot.bytesFromPhone = InterlockedCompareExchange64(&bytesFromPhone, 0, 0);
    snapshot.bytesFromNetwork = InterlockedCompareExchange64(&bytesFromNetwork, 0, 0);
    return snapshot;
}
DWORD WINAPI TunnelServer::acceptLoopThread(void *parameter)
{
    TunnelServer *server = (TunnelServer *)parameter;
    if (server != nullptr)
    {
        server->runAcceptLoop();
    }
    return 0;
}
DWORD WINAPI TunnelServer::clientWorkerThread(void *parameter)
{
    ClientThreadContext *context = (ClientThreadContext *)parameter;
    if (context != nullptr)
    {
        TunnelServer *server = context->server;
        SOCKET clientSocket = context->clientSocket;
        delete context;
        if (server != nullptr && clientSocket != INVALID_SOCKET)
        {
            server->handleClientConnection(clientSocket);
        }
        else if (clientSocket != INVALID_SOCKET)
        {
            closesocket(clientSocket);
        }
    }
    return 0;
}
void TunnelServer::pruneFinishedWorkerHandles()
{
    EnterCriticalSection(&workerHandlesLock);
    size_t writeIndex = 0;
    for (size_t readIndex = 0; readIndex < workerThreadHandles.size(); ++readIndex)
    {
        HANDLE workerHandle = workerThreadHandles[readIndex];
        if (WaitForSingleObject(workerHandle, 0) == WAIT_OBJECT_0)
        {
            CloseHandle(workerHandle);
        }
        else
        {
            workerThreadHandles[writeIndex] = workerHandle;
            ++writeIndex;
        }
    }
    workerThreadHandles.resize(writeIndex);
    LeaveCriticalSection(&workerHandlesLock);
}
void TunnelServer::runAcceptLoop()
{
    while (InterlockedCompareExchange(&stopRequested, 0, 0) == 0)
    {
        SOCKET currentListenSocket = INVALID_SOCKET;
        EnterCriticalSection(&workerHandlesLock);
        currentListenSocket = listenSocket;
        LeaveCriticalSection(&workerHandlesLock);
        if (currentListenSocket == INVALID_SOCKET)
        {
            break;
        }
        SOCKET clientSocket = accept(currentListenSocket, nullptr, nullptr);
        if (clientSocket == INVALID_SOCKET)
        {
            if (InterlockedCompareExchange(&stopRequested, 0, 0) != 0)
            {
                break;
            }
            Sleep(10);
            continue;
        }
        pruneFinishedWorkerHandles();
        ClientThreadContext *context = new ClientThreadContext();
        context->server = this;
        context->clientSocket = clientSocket;
        HANDLE workerHandle = CreateThread(nullptr, 0, &TunnelServer::clientWorkerThread, (void *)context, 0, nullptr);
        if (workerHandle == nullptr)
        {
            closesocket(clientSocket);
            delete context;
            continue;
        }
        EnterCriticalSection(&workerHandlesLock);
        workerThreadHandles.push_back(workerHandle);
        LeaveCriticalSection(&workerHandlesLock);
    }
}
bool TunnelServer::sendAllBytes(SOCKET targetSocket, const char *buffer, size_t byteCount, bool countPhoneToNetwork)
{
    size_t totalSent = 0;
    while (totalSent < byteCount)
    {
        if (InterlockedCompareExchange(&stopRequested, 0, 0) != 0)
        {
            return false;
        }
        int sentBytes = send(targetSocket, buffer + totalSent, (int)(byteCount - totalSent), 0);
        if (sentBytes > 0)
        {
            totalSent += (size_t)sentBytes;
            if (countPhoneToNetwork)
            {
                InterlockedAdd64(&bytesFromPhone, (LONGLONG)sentBytes);
            }
            else
            {
                InterlockedAdd64(&bytesFromNetwork, (LONGLONG)sentBytes);
            }
            continue;
        }
        if (sentBytes == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
        {
            if (!waitSingleSocketEvent(targetSocket, POLLWRNORM, 5000, &stopRequested))
            {
                return false;
            }
            continue;
        }
        return false;
    }
    return true;
}
void TunnelServer::handleClientConnection(SOCKET clientSocket)
{
    InterlockedIncrement64(&totalConnections);
    InterlockedIncrement64(&activeConnections);
    if (!setSocketNonBlocking(clientSocket))
    {
        closesocket(clientSocket);
        InterlockedDecrement64(&activeConnections);
        return;
    }
    BOOL noDelay = TRUE;
    setsockopt(clientSocket, IPPROTO_TCP, TCP_NODELAY, (const char *)&noDelay, (int)sizeof(noDelay));
    char firstChunk[4096];
    int receivedBytes = 0;
    if (!recvWithTimeout(clientSocket, firstChunk, sizeof(firstChunk), 10000, &stopRequested, receivedBytes))
    {
        closesocket(clientSocket);
        InterlockedDecrement64(&activeConnections);
        return;
    }
    std::string initialBytes(firstChunk, (size_t)receivedBytes);
    if ((uint8_t)initialBytes[0] == 0x05)
    {
        handleSocksFiveConnection(clientSocket, initialBytes);
    }
    else
    {
        handleHttpConnection(clientSocket, initialBytes);
    }
    closesocket(clientSocket);
    InterlockedDecrement64(&activeConnections);
}
void TunnelServer::handleSocksFiveConnection(SOCKET clientSocket, const std::string &initialBytes)
{
    std::string buffer = initialBytes;
    while (buffer.size() < 2)
    {
        char extraChunk[256];
        int receivedBytes = 0;
        if (!recvWithTimeout(clientSocket, extraChunk, sizeof(extraChunk), 5000, &stopRequested, receivedBytes))
        {
            return;
        }
        buffer.append(extraChunk, (size_t)receivedBytes);
    }
    size_t methodCount = (size_t)(uint8_t)buffer[1];
    size_t greetingTotalLength = 2 + methodCount;
    while (buffer.size() < greetingTotalLength)
    {
        char extraChunk[256];
        int receivedBytes = 0;
        if (!recvWithTimeout(clientSocket, extraChunk, sizeof(extraChunk), 5000, &stopRequested, receivedBytes))
        {
            return;
        }
        buffer.append(extraChunk, (size_t)receivedBytes);
    }
    bool supportsNoAuthentication = false;
    for (size_t index = 0; index < methodCount; ++index)
    {
        if ((uint8_t)buffer[2 + index] == 0x00)
        {
            supportsNoAuthentication = true;
            break;
        }
    }
    if (!supportsNoAuthentication)
    {
        const uint8_t rejectReply[2] = {0x05, 0xFF};
        sendAllBytes(clientSocket, (const char *)rejectReply, sizeof(rejectReply), false);
        return;
    }
    const uint8_t acceptReply[2] = {0x05, 0x00};
    if (!sendAllBytes(clientSocket, (const char *)acceptReply, sizeof(acceptReply), false))
    {
        return;
    }
    std::string connectBuffer = buffer.substr(greetingTotalLength);
    SocksFiveConnectRequest connectRequest;
    size_t consumedBytes = 0;
    while (!parseSocksFiveConnectFrame((const uint8_t *)connectBuffer.data(), connectBuffer.size(), connectRequest, consumedBytes))
    {
        if (connectBuffer.size() >= 4)
        {
            if ((uint8_t)connectBuffer[0] != 0x05 || (uint8_t)connectBuffer[1] != 0x01 || (uint8_t)connectBuffer[2] != 0x00)
            {
                const uint8_t unsupportedCommandReply[10] = {0x05, 0x07, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
                sendAllBytes(clientSocket, (const char *)unsupportedCommandReply, sizeof(unsupportedCommandReply), false);
                return;
            }
            uint8_t addressType = (uint8_t)connectBuffer[3];
            size_t expectedFrameLength = 0;
            if (addressType == 0x01)
            {
                expectedFrameLength = 10;
            }
            else if (addressType == 0x04)
            {
                expectedFrameLength = 22;
            }
            else if (addressType == 0x03)
            {
                if (connectBuffer.size() >= 5)
                {
                    size_t domainLength = (size_t)(uint8_t)connectBuffer[4];
                    if (domainLength == 0)
                    {
                        const uint8_t failureReply[10] = {0x05, 0x01, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
                        sendAllBytes(clientSocket, (const char *)failureReply, sizeof(failureReply), false);
                        return;
                    }
                    expectedFrameLength = 5 + domainLength + 2;
                }
            }
            else
            {
                const uint8_t unsupportedAddressReply[10] = {0x05, 0x08, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
                sendAllBytes(clientSocket, (const char *)unsupportedAddressReply, sizeof(unsupportedAddressReply), false);
                return;
            }
            if (expectedFrameLength > 0 && connectBuffer.size() >= expectedFrameLength)
            {
                const uint8_t failureReply[10] = {0x05, 0x01, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
                sendAllBytes(clientSocket, (const char *)failureReply, sizeof(failureReply), false);
                return;
            }
        }
        if (connectBuffer.size() >= 512)
        {
            return;
        }
        char extraChunk[512];
        int receivedBytes = 0;
        if (!recvWithTimeout(clientSocket, extraChunk, sizeof(extraChunk), 10000, &stopRequested, receivedBytes))
        {
            return;
        }
        connectBuffer.append(extraChunk, (size_t)receivedBytes);
    }
    SOCKET upstreamSocket = INVALID_SOCKET;
    if (!connectTcpTarget(connectRequest.targetHost, connectRequest.targetPort, &stopRequested, upstreamSocket))
    {
        const uint8_t refusedReply[10] = {0x05, 0x05, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
        sendAllBytes(clientSocket, (const char *)refusedReply, sizeof(refusedReply), false);
        return;
    }
    const uint8_t successReply[10] = {0x05, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
    if (!sendAllBytes(clientSocket, (const char *)successReply, sizeof(successReply), false))
    {
        closesocket(upstreamSocket);
        return;
    }
    if (connectBuffer.size() > consumedBytes)
    {
        std::string earlyPayload = connectBuffer.substr(consumedBytes);
        if (!sendAllBytes(upstreamSocket, earlyPayload.data(), earlyPayload.size(), true))
        {
            closesocket(upstreamSocket);
            return;
        }
    }
    relayBidirectionalTraffic(clientSocket, upstreamSocket);
    closesocket(upstreamSocket);
}
void TunnelServer::handleHttpConnection(SOCKET clientSocket, const std::string &initialBytes)
{
    static constexpr size_t maximumHeaderBytes = 16384;
    std::string accumulated = initialBytes;
    size_t headerEndIndex = accumulated.find("\r\n\r\n");
    while (headerEndIndex == std::string::npos)
    {
        if (accumulated.size() >= maximumHeaderBytes)
        {
            const std::string badRequestResponse = "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n";
            sendAllBytes(clientSocket, badRequestResponse.data(), badRequestResponse.size(), false);
            return;
        }
        char extraChunk[4096];
        int receivedBytes = 0;
        if (!recvWithTimeout(clientSocket, extraChunk, sizeof(extraChunk), 10000, &stopRequested, receivedBytes))
        {
            return;
        }
        accumulated.append(extraChunk, (size_t)receivedBytes);
        headerEndIndex = accumulated.find("\r\n\r\n");
    }
    std::string headerBlock = accumulated.substr(0, headerEndIndex + 4);
    std::string trailingPayload = accumulated.substr(headerEndIndex + 4);
    HttpProxyRequest parsedRequest;
    if (!parseHttpProxyRequest(headerBlock, trailingPayload, parsedRequest))
    {
        const std::string badRequestResponse = "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n";
        sendAllBytes(clientSocket, badRequestResponse.data(), badRequestResponse.size(), false);
        return;
    }
    SOCKET upstreamSocket = INVALID_SOCKET;
    if (!connectTcpTarget(parsedRequest.targetHost, parsedRequest.targetPort, &stopRequested, upstreamSocket))
    {
        const std::string badGatewayResponse = "HTTP/1.1 502 Bad Gateway\r\nConnection: close\r\n\r\n";
        sendAllBytes(clientSocket, badGatewayResponse.data(), badGatewayResponse.size(), false);
        return;
    }
    if (parsedRequest.protocol == RequestProtocol::HttpConnect)
    {
        const std::string establishedResponse = "HTTP/1.1 200 Connection Established\r\n\r\n";
        if (!sendAllBytes(clientSocket, establishedResponse.data(), establishedResponse.size(), false))
        {
            closesocket(upstreamSocket);
            return;
        }
        if (!parsedRequest.trailingPayload.empty())
        {
            if (!sendAllBytes(upstreamSocket, parsedRequest.trailingPayload.data(), parsedRequest.trailingPayload.size(), true))
            {
                closesocket(upstreamSocket);
                return;
            }
        }
    }
    else
    {
        if (!sendAllBytes(upstreamSocket, parsedRequest.rewrittenRequest.data(), parsedRequest.rewrittenRequest.size(), true))
        {
            closesocket(upstreamSocket);
            return;
        }
        if (!parsedRequest.trailingPayload.empty())
        {
            if (!sendAllBytes(upstreamSocket, parsedRequest.trailingPayload.data(), parsedRequest.trailingPayload.size(), true))
            {
                closesocket(upstreamSocket);
                return;
            }
        }
    }
    relayBidirectionalTraffic(clientSocket, upstreamSocket);
    closesocket(upstreamSocket);
}
void TunnelServer::relayBidirectionalTraffic(SOCKET clientSocket, SOCKET upstreamSocket)
{
    static constexpr ULONGLONG idleTimeoutMilliseconds = 120000;
    bool clientInputOpen = true;
    bool upstreamInputOpen = true;
    ULONGLONG lastActivityTick = GetTickCount64();
    char transferBuffer[16384];
    while (clientInputOpen || upstreamInputOpen)
    {
        if (InterlockedCompareExchange(&stopRequested, 0, 0) != 0)
        {
            break;
        }
        if (GetTickCount64() - lastActivityTick > idleTimeoutMilliseconds)
        {
            break;
        }
        WSAPOLLFD pollDescriptors[2];
        std::memset(pollDescriptors, 0, sizeof(pollDescriptors));
        ULONG pollCount = 0;
        int clientSlot = -1;
        int upstreamSlot = -1;
        if (clientInputOpen)
        {
            clientSlot = (int)pollCount;
            pollDescriptors[pollCount].fd = clientSocket;
            pollDescriptors[pollCount].events = POLLRDNORM;
            ++pollCount;
        }
        if (upstreamInputOpen)
        {
            upstreamSlot = (int)pollCount;
            pollDescriptors[pollCount].fd = upstreamSocket;
            pollDescriptors[pollCount].events = POLLRDNORM;
            ++pollCount;
        }
        int pollResult = WSAPoll(pollDescriptors, pollCount, 250);
        if (pollResult < 0)
        {
            break;
        }
        if (pollResult == 0)
        {
            continue;
        }
        if (clientSlot >= 0 && (pollDescriptors[clientSlot].revents & (POLLERR | POLLNVAL)) != 0)
        {
            clientInputOpen = false;
            shutdown(upstreamSocket, SD_SEND);
        }
        else if (clientSlot >= 0 && (pollDescriptors[clientSlot].revents & (POLLRDNORM | POLLHUP)) != 0)
        {
            int receivedBytes = recv(clientSocket, transferBuffer, (int)sizeof(transferBuffer), 0);
            if (receivedBytes > 0)
            {
                lastActivityTick = GetTickCount64();
                if (!sendAllBytes(upstreamSocket, transferBuffer, (size_t)receivedBytes, true))
                {
                    break;
                }
            }
            else if (receivedBytes == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
            {
                clientInputOpen = false;
                shutdown(upstreamSocket, SD_SEND);
            }
        }
        if (upstreamSlot >= 0 && (pollDescriptors[upstreamSlot].revents & (POLLERR | POLLNVAL)) != 0)
        {
            upstreamInputOpen = false;
            shutdown(clientSocket, SD_SEND);
        }
        else if (upstreamSlot >= 0 && (pollDescriptors[upstreamSlot].revents & (POLLRDNORM | POLLHUP)) != 0)
        {
            int receivedBytes = recv(upstreamSocket, transferBuffer, (int)sizeof(transferBuffer), 0);
            if (receivedBytes > 0)
            {
                lastActivityTick = GetTickCount64();
                if (!sendAllBytes(clientSocket, transferBuffer, (size_t)receivedBytes, false))
                {
                    break;
                }
            }
            else if (receivedBytes == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
            {
                upstreamInputOpen = false;
                shutdown(clientSocket, SD_SEND);
            }
        }
    }
}
}

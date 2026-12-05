#ifndef REVERSE_TETHER_TUNNEL_SERVER_HPP
#define REVERSE_TETHER_TUNNEL_SERVER_HPP
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
namespace reverse_tether
{
struct TunnelStatistics
{
    long long totalConnections;
    long long activeConnections;
    long long bytesFromPhone;
    long long bytesFromNetwork;
};
class TunnelServer
{
public:
    TunnelServer();
    ~TunnelServer();
    TunnelServer(const TunnelServer &) = delete;
    TunnelServer &operator=(const TunnelServer &) = delete;
    bool start(uint16_t listenPort, std::string &errorMessage);
    void requestStop();
    void waitForStop();
    uint16_t getBoundPort() const;
    TunnelStatistics getStatistics();
private:
    static DWORD WINAPI acceptLoopThread(void *parameter);
    static DWORD WINAPI clientWorkerThread(void *parameter);
    void runAcceptLoop();
    void handleClientConnection(SOCKET clientSocket);
    void handleSocksFiveConnection(SOCKET clientSocket, const std::string &initialBytes);
    void handleHttpConnection(SOCKET clientSocket, const std::string &initialBytes);
    void relayBidirectionalTraffic(SOCKET clientSocket, SOCKET upstreamSocket);
    bool sendAllBytes(SOCKET targetSocket, const char *buffer, size_t byteCount, bool countPhoneToNetwork);
    void pruneFinishedWorkerHandles();
    SOCKET listenSocket;
    HANDLE acceptThreadHandle;
    CRITICAL_SECTION workerHandlesLock;
    std::vector<HANDLE> workerThreadHandles;
    uint16_t boundPort;
    bool winsockInitialized;
    bool lockInitialized;
    volatile LONG stopRequested;
    volatile LONGLONG totalConnections;
    volatile LONGLONG activeConnections;
    volatile LONGLONG bytesFromPhone;
    volatile LONGLONG bytesFromNetwork;
};
}
#endif

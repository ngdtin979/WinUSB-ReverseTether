#ifndef REVERSE_TETHER_PROTOCOL_PARSER_HPP
#define REVERSE_TETHER_PROTOCOL_PARSER_HPP
#include <cstddef>
#include <cstdint>
#include <string>
namespace reverse_tether
{
enum class RequestProtocol
{
    Unknown,
    HttpConnect,
    HttpForward,
    SocksFive
};
struct HttpProxyRequest
{
    RequestProtocol protocol;
    std::string method;
    std::string targetHost;
    uint16_t targetPort;
    std::string rewrittenRequest;
    std::string trailingPayload;
};
struct SocksFiveConnectRequest
{
    uint8_t addressType;
    std::string targetHost;
    uint16_t targetPort;
};
bool parseHostAndPort(const std::string &authority, uint16_t defaultPort, std::string &targetHost, uint16_t &targetPort);
bool parseHttpProxyRequest(const std::string &rawHeaderBlock, const std::string &trailingPayload, HttpProxyRequest &parsedRequest);
bool parseSocksFiveConnectFrame(const uint8_t *frameBytes, size_t frameLength, SocksFiveConnectRequest &parsedRequest, size_t &consumedBytes);
}
#endif

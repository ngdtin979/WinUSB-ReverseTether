#include "protocol_parser.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>
namespace reverse_tether
{
namespace
{
std::string trimWhitespace(const std::string &text)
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
std::string toLowerAscii(const std::string &text)
{
    std::string lowered = text;
    for (size_t index = 0; index < lowered.size(); ++index)
    {
        lowered[index] = (char)std::tolower((unsigned char)lowered[index]);
    }
    return lowered;
}
bool parsePortNumber(const std::string &portText, uint16_t &parsedPort)
{
    if (portText.empty() || portText.size() > 5)
    {
        return false;
    }
    unsigned int numericPort = 0;
    for (size_t index = 0; index < portText.size(); ++index)
    {
        unsigned char character = (unsigned char)portText[index];
        if (std::isdigit(character) == 0)
        {
            return false;
        }
        numericPort = numericPort * 10U + (unsigned int)(character - '0');
    }
    if (numericPort == 0 || numericPort > 65535U)
    {
        return false;
    }
    parsedPort = (uint16_t)numericPort;
    return true;
}
bool hasInvalidHostCharacter(const std::string &hostName)
{
    if (hostName.empty())
    {
        return true;
    }
    for (size_t index = 0; index < hostName.size(); ++index)
    {
        unsigned char character = (unsigned char)hostName[index];
        if (character <= 0x20 || character >= 0x7F)
        {
            return true;
        }
        if (character == '/' || character == '\\' || character == '@')
        {
            return true;
        }
    }
    return false;
}
}
bool parseHostAndPort(const std::string &authority, uint16_t defaultPort, std::string &targetHost, uint16_t &targetPort)
{
    std::string trimmed = trimWhitespace(authority);
    if (trimmed.empty())
    {
        return false;
    }
    if (trimmed[0] == '[')
    {
        size_t closeBracketIndex = trimmed.find(']');
        if (closeBracketIndex == std::string::npos || closeBracketIndex <= 1)
        {
            return false;
        }
        std::string bracketHost = trimmed.substr(1, closeBracketIndex - 1);
        if (hasInvalidHostCharacter(bracketHost))
        {
            return false;
        }
        if (closeBracketIndex + 1 == trimmed.size())
        {
            targetHost = bracketHost;
            targetPort = defaultPort;
            return true;
        }
        if (trimmed[closeBracketIndex + 1] != ':')
        {
            return false;
        }
        uint16_t parsedPort = 0;
        if (!parsePortNumber(trimmed.substr(closeBracketIndex + 2), parsedPort))
        {
            return false;
        }
        targetHost = bracketHost;
        targetPort = parsedPort;
        return true;
    }
    size_t firstColon = trimmed.find(':');
    size_t lastColon = trimmed.rfind(':');
    if (firstColon != lastColon)
    {
        if (hasInvalidHostCharacter(trimmed))
        {
            return false;
        }
        targetHost = trimmed;
        targetPort = defaultPort;
        return true;
    }
    if (firstColon != std::string::npos)
    {
        std::string hostPart = trimmed.substr(0, firstColon);
        std::string portPart = trimmed.substr(firstColon + 1);
        uint16_t parsedPort = 0;
        if (hasInvalidHostCharacter(hostPart) || !parsePortNumber(portPart, parsedPort))
        {
            return false;
        }
        targetHost = hostPart;
        targetPort = parsedPort;
        return true;
    }
    if (hasInvalidHostCharacter(trimmed))
    {
        return false;
    }
    targetHost = trimmed;
    targetPort = defaultPort;
    return true;
}
bool parseHttpProxyRequest(const std::string &rawHeaderBlock, const std::string &trailingPayload, HttpProxyRequest &parsedRequest)
{
    parsedRequest = HttpProxyRequest();
    parsedRequest.protocol = RequestProtocol::Unknown;
    parsedRequest.targetPort = 0;
    parsedRequest.trailingPayload = trailingPayload;
    size_t lineEnd = rawHeaderBlock.find("\r\n");
    if (lineEnd == std::string::npos)
    {
        return false;
    }
    std::string requestLine = rawHeaderBlock.substr(0, lineEnd);
    size_t firstSpace = requestLine.find(' ');
    if (firstSpace == std::string::npos || firstSpace == 0)
    {
        return false;
    }
    size_t secondSpace = requestLine.find(' ', firstSpace + 1);
    if (secondSpace == std::string::npos || secondSpace <= firstSpace + 1)
    {
        return false;
    }
    std::string method = requestLine.substr(0, firstSpace);
    std::string requestTarget = requestLine.substr(firstSpace + 1, secondSpace - firstSpace - 1);
    std::string httpVersion = trimWhitespace(requestLine.substr(secondSpace + 1));
    if (httpVersion.compare(0, 5, "HTTP/") != 0)
    {
        return false;
    }
    parsedRequest.method = method;
    if (method == "CONNECT")
    {
        if (!parseHostAndPort(requestTarget, 443, parsedRequest.targetHost, parsedRequest.targetPort))
        {
            return false;
        }
        parsedRequest.protocol = RequestProtocol::HttpConnect;
        return true;
    }
    std::vector<std::string> preservedHeaders;
    std::string hostHeaderValue;
    size_t cursor = lineEnd + 2;
    while (cursor < rawHeaderBlock.size())
    {
        size_t nextLineEnd = rawHeaderBlock.find("\r\n", cursor);
        if (nextLineEnd == std::string::npos)
        {
            nextLineEnd = rawHeaderBlock.size();
        }
        std::string headerLine = rawHeaderBlock.substr(cursor, nextLineEnd - cursor);
        cursor = nextLineEnd + 2;
        if (headerLine.empty())
        {
            break;
        }
        size_t colonIndex = headerLine.find(':');
        if (colonIndex == std::string::npos)
        {
            continue;
        }
        std::string headerNameLower = toLowerAscii(trimWhitespace(headerLine.substr(0, colonIndex)));
        std::string headerValue = trimWhitespace(headerLine.substr(colonIndex + 1));
        if (headerNameLower == "host")
        {
            hostHeaderValue = headerValue;
        }
        if (headerNameLower == "proxy-connection" || headerNameLower == "proxy-authorization" || headerNameLower == "connection")
        {
            continue;
        }
        preservedHeaders.push_back(headerLine);
    }
    std::string originTarget = requestTarget;
    std::string targetAuthority;
    std::string loweredTarget = toLowerAscii(requestTarget);
    if (loweredTarget.compare(0, 7, "http://") == 0)
    {
        std::string remainder = requestTarget.substr(7);
        size_t pathIndex = remainder.find('/');
        if (pathIndex == std::string::npos)
        {
            size_t queryIndex = remainder.find('?');
            if (queryIndex == std::string::npos)
            {
                targetAuthority = remainder;
                originTarget = "/";
            }
            else
            {
                targetAuthority = remainder.substr(0, queryIndex);
                originTarget = "/" + remainder.substr(queryIndex);
            }
        }
        else
        {
            targetAuthority = remainder.substr(0, pathIndex);
            originTarget = remainder.substr(pathIndex);
        }
    }
    else
    {
        targetAuthority = hostHeaderValue;
    }
    if (!parseHostAndPort(targetAuthority, 80, parsedRequest.targetHost, parsedRequest.targetPort))
    {
        return false;
    }
    parsedRequest.protocol = RequestProtocol::HttpForward;
    parsedRequest.rewrittenRequest = method + " " + originTarget + " " + httpVersion + "\r\n";
    if (hostHeaderValue.empty())
    {
        if (parsedRequest.targetPort == 80)
        {
            parsedRequest.rewrittenRequest += "Host: " + parsedRequest.targetHost + "\r\n";
        }
        else
        {
            parsedRequest.rewrittenRequest += "Host: " + targetAuthority + "\r\n";
        }
    }
    for (size_t index = 0; index < preservedHeaders.size(); ++index)
    {
        parsedRequest.rewrittenRequest += preservedHeaders[index] + "\r\n";
    }
    parsedRequest.rewrittenRequest += "Connection: close\r\n\r\n";
    return true;
}
bool parseSocksFiveConnectFrame(const uint8_t *frameBytes, size_t frameLength, SocksFiveConnectRequest &parsedRequest, size_t &consumedBytes)
{
    parsedRequest = SocksFiveConnectRequest();
    parsedRequest.addressType = 0;
    parsedRequest.targetPort = 0;
    consumedBytes = 0;
    if (frameBytes == nullptr || frameLength < 7)
    {
        return false;
    }
    if (frameBytes[0] != 0x05 || frameBytes[1] != 0x01 || frameBytes[2] != 0x00)
    {
        return false;
    }
    uint8_t addressType = frameBytes[3];
    parsedRequest.addressType = addressType;
    size_t portOffset = 0;
    if (addressType == 0x01)
    {
        if (frameLength < 10)
        {
            return false;
        }
        char ipv4Buffer[32];
        std::snprintf(ipv4Buffer, sizeof(ipv4Buffer), "%u.%u.%u.%u", (unsigned int)frameBytes[4], (unsigned int)frameBytes[5], (unsigned int)frameBytes[6], (unsigned int)frameBytes[7]);
        parsedRequest.targetHost = ipv4Buffer;
        portOffset = 8;
    }
    else if (addressType == 0x03)
    {
        size_t domainLength = (size_t)frameBytes[4];
        if (domainLength == 0 || frameLength < 5 + domainLength + 2)
        {
            return false;
        }
        parsedRequest.targetHost.assign((const char *)(frameBytes + 5), domainLength);
        if (hasInvalidHostCharacter(parsedRequest.targetHost))
        {
            return false;
        }
        portOffset = 5 + domainLength;
    }
    else if (addressType == 0x04)
    {
        if (frameLength < 22)
        {
            return false;
        }
        char ipv6Buffer[64];
        std::snprintf(ipv6Buffer, sizeof(ipv6Buffer), "%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x:%02x%02x",
            (unsigned int)frameBytes[4], (unsigned int)frameBytes[5], (unsigned int)frameBytes[6], (unsigned int)frameBytes[7],
            (unsigned int)frameBytes[8], (unsigned int)frameBytes[9], (unsigned int)frameBytes[10], (unsigned int)frameBytes[11],
            (unsigned int)frameBytes[12], (unsigned int)frameBytes[13], (unsigned int)frameBytes[14], (unsigned int)frameBytes[15],
            (unsigned int)frameBytes[16], (unsigned int)frameBytes[17], (unsigned int)frameBytes[18], (unsigned int)frameBytes[19]);
        parsedRequest.targetHost = ipv6Buffer;
        portOffset = 20;
    }
    else
    {
        return false;
    }
    uint16_t port = (uint16_t)(((uint16_t)frameBytes[portOffset] << 8) | (uint16_t)frameBytes[portOffset + 1]);
    if (port == 0)
    {
        return false;
    }
    parsedRequest.targetPort = port;
    consumedBytes = portOffset + 2;
    return true;
}
}

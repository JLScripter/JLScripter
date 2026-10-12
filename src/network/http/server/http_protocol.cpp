#include "network/http/server/http_protocol.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <stdexcept>

namespace
{
    [[noreturn]] void protocolError(int status, const std::string &message)
    {
        throw std::runtime_error("HTTP:" + std::to_string(status) + ":" + message);
    }

    bool tokenCharacter(unsigned char c)
    {
        return std::isalnum(c) || c == '!' || c == '#' || c == '$' || c == '%' ||
               c == '&' || c == '\'' || c == '*' || c == '+' || c == '-' || c == '.' ||
               c == '^' || c == '_' || c == '`' || c == '|' || c == '~';
    }
}

std::string httpLower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c)
                   { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string httpTrim(std::string value)
{
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
        value.erase(value.begin());
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
        value.pop_back();
    return value;
}

std::string httpReason(int status)
{
    switch (status)
    {
    case 200:
        return "OK";
    case 201:
        return "Created";
    case 204:
        return "No Content";
    case 400:
        return "Bad Request";
    case 401:
        return "Unauthorized";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 405:
        return "Method Not Allowed";
    case 408:
        return "Request Timeout";
    case 413:
        return "Payload Too Large";
    case 415:
        return "Unsupported Media Type";
    case 422:
        return "Unprocessable Content";
    case 429:
        return "Too Many Requests";
    case 431:
        return "Request Header Fields Too Large";
    case 500:
        return "Internal Server Error";
    case 501:
        return "Not Implemented";
    case 503:
        return "Service Unavailable";
    case 505:
        return "HTTP Version Not Supported";
    default:
        return status >= 400 ? "Error" : "OK";
    }
}

HttpProtocolReader::HttpProtocolReader(Receiver receiverValue, HttpProtocolLimits limitValues)
    : receiver(std::move(receiverValue)), limits(limitValues) {}

bool HttpProtocolReader::receiveMore()
{
    if (peerClosed)
        return false;
    char block[8192];
    const int received = receiver(block, static_cast<int>(sizeof(block)));
    if (received <= 0)
    {
        peerClosed = true;
        return false;
    }
    buffer.append(block, static_cast<std::size_t>(received));
    return true;
}

std::string HttpProtocolReader::readLine(std::size_t limit, const char *description)
{
    for (;;)
    {
        const std::size_t end = buffer.find("\r\n");
        if (end != std::string::npos)
        {
            if (end > limit)
                protocolError(431, std::string(description) + " excede o limite");
            std::string line = buffer.substr(0, end);
            buffer.erase(0, end + 2);
            return line;
        }
        if (buffer.size() > limit + 2)
            protocolError(431, std::string(description) + " excede o limite");
        if (!receiveMore())
            protocolError(400, std::string(description) + " incompleta");
    }
}

std::size_t HttpProtocolReader::parseSize(const std::string &text, int base, const char *description) const
{
    if (text.empty())
        protocolError(400, std::string(description) + " vazio");
    std::size_t value = 0;
    for (unsigned char c : text)
    {
        unsigned digit = 99;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        if (digit >= static_cast<unsigned>(base))
            protocolError(400, std::string(description) + " invalido");
        if (value > (std::numeric_limits<std::size_t>::max() - digit) / static_cast<std::size_t>(base))
            protocolError(413, std::string(description) + " excede o limite numerico");
        value = value * static_cast<std::size_t>(base) + digit;
    }
    return value;
}

void HttpProtocolReader::readFixedBody(std::size_t size, std::string &body)
{
    if (size > limits.body)
        protocolError(413, "corpo excede o limite configurado");
    while (buffer.size() < size)
        if (!receiveMore())
            protocolError(400, "corpo HTTP incompleto");
    body.assign(buffer.data(), size);
    buffer.erase(0, size);
}

void HttpProtocolReader::readChunkedBody(std::string &body)
{
    body.clear();
    for (;;)
    {
        std::string sizeLine = readLine(limits.headerLine, "linha de chunk");
        const std::size_t extension = sizeLine.find(';');
        const std::size_t chunkSize = parseSize(httpTrim(sizeLine.substr(0, extension)), 16, "tamanho de chunk");
        if (chunkSize > limits.body - body.size())
            protocolError(413, "corpo chunked excede o limite configurado");
        if (chunkSize == 0)
        {
            std::size_t trailerBytes = 0;
            std::size_t trailerCount = 0;
            for (;;)
            {
                const std::string trailer = readLine(limits.headerLine, "trailer HTTP");
                trailerBytes += trailer.size() + 2;
                if (trailerBytes > limits.totalHeaders || ++trailerCount > limits.headerCount)
                    protocolError(431, "trailers excedem o limite");
                if (trailer.empty())
                    return;
                if (trailer.find(':') == std::string::npos)
                    protocolError(400, "trailer HTTP invalido");
            }
        }
        while (buffer.size() < chunkSize + 2)
            if (!receiveMore())
                protocolError(400, "chunk HTTP incompleto");
        body.append(buffer.data(), chunkSize);
        if (buffer[chunkSize] != '\r' || buffer[chunkSize + 1] != '\n')
            protocolError(400, "chunk sem CRLF final");
        buffer.erase(0, chunkSize + 2);
    }
}

bool HttpProtocolReader::read(ParsedHttpRequest &request)
{
    request = ParsedHttpRequest{};
    while (buffer.empty())
        if (!receiveMore())
            return false;

    const std::string firstLine = readLine(limits.requestLine, "request line");
    const std::size_t firstSpace = firstLine.find(' ');
    const std::size_t secondSpace = firstSpace == std::string::npos ? std::string::npos : firstLine.find(' ', firstSpace + 1);
    if (firstSpace == std::string::npos || secondSpace == std::string::npos || firstLine.find(' ', secondSpace + 1) != std::string::npos)
        protocolError(400, "request line invalida");
    request.method = firstLine.substr(0, firstSpace);
    request.target = firstLine.substr(firstSpace + 1, secondSpace - firstSpace - 1);
    request.version = firstLine.substr(secondSpace + 1);
    if (request.method.empty() || !std::all_of(request.method.begin(), request.method.end(), tokenCharacter))
        protocolError(400, "metodo HTTP invalido");
    if (request.target.empty() || request.target.front() != '/')
        protocolError(400, "request target invalido");
    if (request.version != "HTTP/1.1" && request.version != "HTTP/1.0")
        protocolError(505, "versao HTTP nao suportada");

    std::size_t headerBytes = 0;
    std::size_t headerCount = 0;
    for (;;)
    {
        const std::string line = readLine(limits.headerLine, "linha de cabecalho");
        headerBytes += line.size() + 2;
        if (headerBytes > limits.totalHeaders || ++headerCount > limits.headerCount)
            protocolError(431, "cabecalhos excedem o limite");
        if (line.empty())
            break;
        if (line.front() == ' ' || line.front() == '\t')
            protocolError(400, "cabecalho continuado nao permitido");
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0)
            protocolError(400, "cabecalho invalido");
        const std::string name = httpLower(line.substr(0, colon));
        if (!std::all_of(name.begin(), name.end(), tokenCharacter))
            protocolError(400, "nome de cabecalho invalido");
        const std::string value = httpTrim(line.substr(colon + 1));
        auto inserted = request.headers.emplace(name, value);
        if (!inserted.second)
        {
            if (name == "content-length" && inserted.first->second != value)
                protocolError(400, "Content-Length conflitante");
            inserted.first->second += ", " + value;
        }
    }

    const auto contentLength = request.headers.find("content-length");
    const auto transferEncoding = request.headers.find("transfer-encoding");
    if (contentLength != request.headers.end() && transferEncoding != request.headers.end())
        protocolError(400, "Content-Length e Transfer-Encoding nao podem ser combinados");
    if (transferEncoding != request.headers.end())
    {
        if (httpLower(httpTrim(transferEncoding->second)) != "chunked")
            protocolError(501, "Transfer-Encoding nao suportado");
        readChunkedBody(request.body);
    }
    else if (contentLength != request.headers.end())
    {
        readFixedBody(parseSize(httpTrim(contentLength->second), 10, "Content-Length"), request.body);
    }

    const std::string connection = request.headers.count("connection") ? httpLower(request.headers.at("connection")) : "";
    request.keepAlive = request.version == "HTTP/1.1" ? connection != "close" : connection == "keep-alive";
    return true;
}

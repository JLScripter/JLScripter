#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>

struct HttpProtocolLimits
{
    std::size_t requestLine = 8 * 1024;
    std::size_t headerLine = 8 * 1024;
    std::size_t totalHeaders = 64 * 1024;
    std::size_t headerCount = 100;
    std::size_t body = 16 * 1024 * 1024;
};

struct ParsedHttpRequest
{
    std::string method;
    std::string target;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    bool keepAlive = false;
};

class HttpProtocolReader
{
public:
    using Receiver = std::function<int(char *, int)>;

    explicit HttpProtocolReader(Receiver receiver, HttpProtocolLimits limits = {});

    // Retorna false quando o cliente fecha a conexao sem iniciar outro request.
    // Erros de protocolo sao reportados com "HTTP:<status>:<mensagem>".
    bool read(ParsedHttpRequest &request);

private:
    bool receiveMore();
    std::string readLine(std::size_t limit, const char *description);
    std::size_t parseSize(const std::string &text, int base, const char *description) const;
    void readFixedBody(std::size_t size, std::string &body);
    void readChunkedBody(std::string &body);

    Receiver receiver;
    HttpProtocolLimits limits;
    std::string buffer;
    bool peerClosed = false;
};

std::string httpLower(std::string value);
std::string httpTrim(std::string value);
std::string httpReason(int status);


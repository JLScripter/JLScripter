#include "network/http/server/http_server.hpp"
#include "network/http/server/http_multipart.hpp"
#include "network/http/server/http_protocol.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketType = SOCKET;
#define CLOSE_SOCKET(s) closesocket(s)
#define INVALID_SOCKET_VALUE INVALID_SOCKET
#define SHUTDOWN_BOTH SD_BOTH
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketType = int;
#define CLOSE_SOCKET(s) ::close(s)
#define INVALID_SOCKET_VALUE (-1)
#define SHUTDOWN_BOTH SHUT_RDWR
#define SOCKET_ERROR (-1)
#endif

namespace
{
    int winsockReferences = 0;
    std::mutex winsockMutex;
    std::atomic<bool> globalStop{false};
    thread_local HttpServer *currentWorkerServer = nullptr;
    thread_local bool stopAfterResponse = false;

    bool setSocketBlocking(SocketType socket, bool blocking)
    {
#ifdef _WIN32
        u_long nonblocking = blocking ? 0 : 1;
        return ioctlsocket(socket, FIONBIO, &nonblocking) == 0;
#else
        const auto flags = fcntl(socket, F_GETFL, 0);
        return flags != -1 && fcntl(socket, F_SETFL,
                                   blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK) != -1;
#endif
    }

    int waitReadable(SocketType socket)
    {
#ifdef _WIN32
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(socket, &readable);
        timeval interval{0, 100000};
        return select(0, &readable, nullptr, nullptr, &interval);
#else
        pollfd readable{socket, POLLIN, 0};
        return poll(&readable, 1, 100);
#endif
    }

    std::string upper(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
                       { return static_cast<char>(std::toupper(c)); });
        return value;
    }

    std::string urlDecode(const std::string &text, bool plusAsSpace = false)
    {
        std::string result;
        const auto hex = [](char c)
        { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; if (c >= 'A' && c <= 'F') return c - 'A' + 10; return -1; };
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == '%' && i + 2 < text.size())
            {
                const int high = hex(text[i + 1]), low = hex(text[i + 2]);
                if (high >= 0 && low >= 0)
                {
                    result.push_back(static_cast<char>((high << 4) | low));
                    i += 2;
                    continue;
                }
            }
            result.push_back(plusAsSpace && text[i] == '+' ? ' ' : text[i]);
        }
        return result;
    }

    std::vector<std::string> pathSegments(const std::string &path)
    {
        std::vector<std::string> result;
        std::size_t start = 1;
        while (start <= path.size())
        {
            const std::size_t end = path.find('/', start);
            result.push_back(path.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
        return result;
    }

    bool sendAll(SocketType socket, const char *data, std::size_t size)
    {
        std::size_t sent = 0;
        while (sent < size)
        {
            const int amount = static_cast<int>(std::min<std::size_t>(size - sent, 1024 * 1024));
            const int result = send(socket, data + sent, amount, 0);
            if (result <= 0)
                return false;
            sent += static_cast<std::size_t>(result);
        }
        return true;
    }
    bool sendAll(SocketType socket, const std::string &data) { return sendAll(socket, data.data(), data.size()); }

    bool hasHeader(const Response &response, const std::string &name)
    {
        const std::string wanted = httpLower(name);
        for (const auto &entry : response.cabecalhos())
            if (httpLower(entry.first) == wanted)
                return true;
        return false;
    }

    std::string join(const std::vector<std::string> &values, const std::string &separator)
    {
        std::string result;
        for (const auto &value : values)
        {
            if (!result.empty())
                result += separator;
            result += value;
        }
        return result;
    }
    std::string join(const std::set<std::string> &values, const std::string &separator)
    {
        return join(std::vector<std::string>(values.begin(), values.end()), separator);
    }

    std::string responseHeaders(const Response &response, bool keepAlive, bool chunked, std::size_t length, bool includeLength)
    {
        std::string raw = "HTTP/1.1 " + std::to_string(response.status()) + " " + httpReason(response.status()) + "\r\n";
        if (!hasHeader(response, "Content-Type"))
            raw += std::string("Content-Type: ") + (response.ehJson() ? "application/json; charset=utf-8" : "text/plain; charset=utf-8") + "\r\n";
        if (chunked)
            raw += "Transfer-Encoding: chunked\r\n";
        else if (includeLength)
            raw += "Content-Length: " + std::to_string(length) + "\r\n";
        raw += std::string("Connection: ") + (keepAlive ? "keep-alive" : "close") + "\r\n";
        raw += "Server: JLScript\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n";
        for (const auto &entry : response.cabecalhos())
        {
            const std::string name = httpLower(entry.first);
            if (name == "content-length" || name == "transfer-encoding" || name == "connection")
                continue;
            raw += entry.first + ": " + entry.second + "\r\n";
        }
        return raw + "\r\n";
    }

    void addCorsHeaders(Response &response, const HttpServer::CorsOptions &cors, const std::set<std::string> &allowed)
    {
        if (!cors.enabled)
            return;
        if (!hasHeader(response, "Access-Control-Allow-Origin"))
            response.cabecalho("Access-Control-Allow-Origin", cors.origin);
        if (!hasHeader(response, "Access-Control-Allow-Methods"))
            response.cabecalho("Access-Control-Allow-Methods", cors.methods.empty() ? join(allowed, ", ") : join(cors.methods, ", "));
        if (!cors.headers.empty() && !hasHeader(response, "Access-Control-Allow-Headers"))
            response.cabecalho("Access-Control-Allow-Headers", join(cors.headers, ", "));
        if (cors.credentials && !hasHeader(response, "Access-Control-Allow-Credentials"))
            response.cabecalho("Access-Control-Allow-Credentials", "true");
        if (cors.maxAge > 0 && !hasHeader(response, "Access-Control-Max-Age"))
            response.cabecalho("Access-Control-Max-Age", std::to_string(cors.maxAge));
    }

    int protocolStatus(const std::exception &error)
    {
        const std::string message = error.what();
        if (message.rfind("HTTP:", 0) != 0)
            return 500;
        const std::size_t separator = message.find(':', 5);
        try
        {
            return std::stoi(message.substr(5, separator - 5));
        }
        catch (...)
        {
            return 400;
        }
    }
    std::string protocolMessage(const std::exception &error)
    {
        const std::string message = error.what();
        const std::size_t separator = message.rfind("HTTP:", 0) == 0 ? message.find(':', 5) : std::string::npos;
        return separator == std::string::npos ? "erro interno" : message.substr(separator + 1);
    }

    void validateRoute(const std::string &route)
    {
        if (route.empty() || route.front() != '/')
            throw std::runtime_error("Rota invalida: '" + route + "' (deve comecar com '/').");
    }

    std::vector<std::string> localIpv4Addresses()
    {
        std::vector<std::string> result;
        char hostname[256]{};
        if (gethostname(hostname, sizeof(hostname)) != 0)
            return result;
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *addresses = nullptr;
        if (getaddrinfo(hostname, nullptr, &hints, &addresses) != 0)
            return result;
        for (addrinfo *current = addresses; current; current = current->ai_next)
        {
            const auto *address = reinterpret_cast<const sockaddr_in *>(current->ai_addr);
            char text[INET_ADDRSTRLEN]{};
            if (inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text)) && std::string(text) != "127.0.0.1")
            {
                if (std::find(result.begin(), result.end(), text) == result.end())
                    result.emplace_back(text);
            }
        }
        freeaddrinfo(addresses);
        return result;
    }
}

HttpServer::HttpServer(int port, std::string host)
    : NativeObject("api"), portaServidor(port), hostServidor(std::move(host))
{
    if (port < 1 || port > 65535)
        throw std::runtime_error("Porta HTTP invalida: " + std::to_string(port) + " (use 1-65535).");
    if (hostServidor != "127.0.0.1" && hostServidor != "0.0.0.0" && hostServidor != "localhost")
        throw std::runtime_error("Host HTTP invalido. Use 127.0.0.1, localhost ou 0.0.0.0.");
}
HttpServer::~HttpServer() { parar(); }

void HttpServer::get(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasGet[r] = std::move(h);
}
void HttpServer::post(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasPost[r] = std::move(h);
}
void HttpServer::put(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasPut[r] = std::move(h);
}
void HttpServer::patch(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasPatch[r] = std::move(h);
}
void HttpServer::remover(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasDelete[r] = std::move(h);
}
void HttpServer::head(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasHead[r] = std::move(h);
}
void HttpServer::options(const std::string &r, Handler h)
{
    validateRoute(r);
    std::lock_guard<std::mutex> l(mutexRotas);
    rotasOptions[r] = std::move(h);
}
void HttpServer::usar(Middleware middleware)
{
    std::lock_guard<std::mutex> l(mutexRotas);
    middlewares.push_back(std::move(middleware));
}
void HttpServer::cors(CorsOptions optionsValue)
{
    if (optionsValue.origin.empty())
        optionsValue.origin = "*";
    optionsValue.enabled = true;
    std::lock_guard<std::mutex> l(mutexRotas);
    corsOptions = std::move(optionsValue);
}

void HttpServer::configurarPorta(int port)
{
    if (executando())
        throw std::runtime_error("ArgumentError: pare o servidor antes de mudar a porta.");
    if (port < 1 || port > 65535)
        throw std::runtime_error("ArgumentError: porta HTTP deve estar entre 1 e 65535.");
    portaServidor = port;
}

std::string HttpServer::url() const
{
    const std::string address = hostServidor == "0.0.0.0" ? "127.0.0.1" : hostServidor;
    return "http://" + address + ":" + std::to_string(portaServidor);
}

void HttpServer::iniciar()
{
    if (ativo)
        throw std::runtime_error("Servidor HTTP ja esta em execucao na porta " + std::to_string(portaServidor) + ".");
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(winsockMutex);
        if (winsockReferences == 0)
        {
            WSADATA data;
            if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
                throw std::runtime_error("Falha ao inicializar Winsock.");
        }
        ++winsockReferences;
    }
#endif
    winsockLiberado = false;
    const SocketType listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == INVALID_SOCKET_VALUE)
    {
        liberarWinsock();
        throw std::runtime_error("Falha ao criar socket HTTP.");
    }
#ifdef _WIN32
    BOOL exclusive = TRUE;
    setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char *>(&exclusive), sizeof(exclusive));
#else
    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(portaServidor));
    const std::string bindHost = hostServidor == "localhost" ? "127.0.0.1" : hostServidor;
    if (inet_pton(AF_INET, bindHost.c_str(), &address.sin_addr) != 1)
    {
        CLOSE_SOCKET(listener);
        liberarWinsock();
        throw std::runtime_error("Host HTTP invalido: " + hostServidor);
    }
    if (bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == SOCKET_ERROR)
    {
#ifdef _WIN32
        const std::string detail = std::to_string(WSAGetLastError());
#else
        const std::string detail = std::strerror(errno);
#endif
        CLOSE_SOCKET(listener);
        liberarWinsock();
        throw std::runtime_error("Falha ao vincular a porta " + std::to_string(portaServidor) + " (talvez ja esteja em uso): " + detail);
    }
    if (listen(listener, static_cast<int>(maxFila)) == SOCKET_ERROR)
    {
        CLOSE_SOCKET(listener);
        liberarWinsock();
        throw std::runtime_error("Falha ao escutar na porta " + std::to_string(portaServidor) + ".");
    }
    if (!setSocketBlocking(listener, false))
    {
        CLOSE_SOCKET(listener);
        liberarWinsock();
        throw std::runtime_error("HttpListenError: falha ao configurar o socket de escuta.");
    }
    socketOuvinte = static_cast<long long>(listener);
    parando = false;
    ativo = true;
    for (std::size_t i = 0; i < numeroWorkers; ++i)
        workers.emplace_back(&HttpServer::workerLoop, this);
    threadServidor = std::thread(&HttpServer::aceitarConexoes, this);
    std::cout << "[ JLScript API ]\nServidor iniciado\nHost: " << hostServidor << "\nPorta: " << portaServidor
              << "\nURL: http://" << (hostServidor == "0.0.0.0" ? "127.0.0.1" : hostServidor) << ':' << portaServidor
              << "\nExposto na rede local: " << (hostServidor == "0.0.0.0" ? "SIM" : "NAO");
    if (hostServidor == "0.0.0.0")
    {
        for (const std::string &address : localIpv4Addresses())
            std::cout << "\nRede: http://" << address << ':' << portaServidor;
    }
    std::cout << "\nCtrl+C para encerrar.\n";
}

void HttpServer::parar()
{
    // The callback's HTTP reply still belongs to this worker. Let it flush
    // before the interpreter sees the server as stopped and joins workers.
    if (currentWorkerServer == this)
    {
        stopAfterResponse = true;
        return;
    }
    solicitarParadaLocal();
    if (threadServidor.joinable())
        threadServidor.join();
    const auto listener = socketOuvinte.exchange(-1);
    if (listener != -1)
        CLOSE_SOCKET(static_cast<SocketType>(listener));
    {
        std::lock_guard<std::mutex> lock(mutexFila);
        for (long long client : socketsAtivos)
            shutdown(static_cast<SocketType>(client), SHUTDOWN_BOTH);
    }
    for (auto &worker : workers)
        if (worker.joinable())
            worker.join();
    workers.clear();
    {
        std::lock_guard<std::mutex> lock(mutexFila);
        while (!filaClientes.empty())
        {
            CLOSE_SOCKET(static_cast<SocketType>(filaClientes.front()));
            filaClientes.pop_front();
        }
    }
    liberarWinsock();
}

void HttpServer::liberarWinsock()
{
#ifdef _WIN32
    if (winsockLiberado.exchange(true))
        return;
    std::lock_guard<std::mutex> lock(winsockMutex);
    if (winsockReferences > 0 && --winsockReferences == 0)
        WSACleanup();
#endif
}
int HttpServer::porta() const { return portaServidor; }
void HttpServer::solicitarParadaLocal()
{
    {
        // The queue predicate must change under its mutex so a worker cannot
        // miss the shutdown notification between checking it and sleeping.
        std::lock_guard<std::mutex> lock(mutexFila);
        parando = true;
    }
    condicaoFila.notify_all();
    ativo = false;
}

bool HttpServer::executando() const { return ativo.load(); }
void HttpServer::solicitarParada() { globalStop = true; }
bool HttpServer::paradaSolicitada() { return globalStop.load(); }
void HttpServer::limparParadaSolicitada() { globalStop = false; }

void HttpServer::aceitarConexoes()
{
    const auto listener = static_cast<SocketType>(socketOuvinte.load());
    while (!parando)
    {
        // The owner closes the listener after this loop exits. A timed
        // readiness wait avoids closing a Winsock handle during accept().
        if (waitReadable(listener) <= 0 || parando)
            continue;
        const SocketType client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET_VALUE)
        {
            if (parando)
                break;
            continue;
        }
        if (!setSocketBlocking(client, true))
        {
            CLOSE_SOCKET(client);
            continue;
        }
        bool accepted = false;
        {
            std::lock_guard<std::mutex> lock(mutexFila);
            if (!parando && filaClientes.size() < maxFila)
            {
                filaClientes.push_back(static_cast<long long>(client));
                accepted = true;
            }
        }
        if (accepted)
            condicaoFila.notify_one();
        else
        {
            if (!parando)
                sendAll(client, "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            CLOSE_SOCKET(client);
        }
    }
    condicaoFila.notify_all();
}

void HttpServer::workerLoop()
{
    currentWorkerServer = this;
    for (;;)
    {
        long long client = -1;
        {
            std::unique_lock<std::mutex> lock(mutexFila);
            condicaoFila.wait(lock, [&]
                              { return parando || !filaClientes.empty(); });
            if (parando)
                return;
            client = filaClientes.front();
            filaClientes.pop_front();
            socketsAtivos.insert(client);
        }
        stopAfterResponse = false;
        atenderConexao(client);
        {
            std::lock_guard<std::mutex> lock(mutexFila);
            socketsAtivos.erase(client);
            shutdown(static_cast<SocketType>(client), SHUTDOWN_BOTH);
            CLOSE_SOCKET(static_cast<SocketType>(client));
        }
        if (stopAfterResponse)
        {
            solicitarParadaLocal();
            return;
        }
    }
}

void HttpServer::atenderConexao(long long socketValue)
{
    const SocketType client = static_cast<SocketType>(socketValue);
#ifdef _WIN32
    DWORD timeout = 5000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&timeout), sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&timeout), sizeof(timeout));
#else
    timeval timeout{5, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#endif
    char remote[INET_ADDRSTRLEN] = "";
    sockaddr_in peer{};
#ifdef _WIN32
    int peerLength = sizeof(peer);
#else
    socklen_t peerLength = sizeof(peer);
#endif
    if (getpeername(client, reinterpret_cast<sockaddr *>(&peer), &peerLength) == 0)
        inet_ntop(AF_INET, &peer.sin_addr, remote, sizeof(remote));
    HttpProtocolReader reader([&](char *data, int size)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        // Winsock may leave recv() waiting on a partial request during shutdown.
        // Bound each readiness wait so idle clients observe parando promptly.
        while (!parando && std::chrono::steady_clock::now() < deadline)
        {
            const int ready = waitReadable(client);
            if (ready < 0)
                return -1;
            if (ready > 0 && !parando)
                return static_cast<int>(recv(client, data, size, 0));
        }
        return -1;
    });
    for (std::size_t requestNumber = 0; requestNumber < 100 && !parando; ++requestNumber)
    {
        ParsedHttpRequest parsed;
        try
        {
            if (!reader.read(parsed))
                break;
            Request request;
            request.metodo = upper(parsed.method);
            request.url = parsed.target;
            request.corpo = std::move(parsed.body);
            request.cabecalhos = std::move(parsed.headers);
            request.versaoHttp = parsed.version;
            request.manterConexao = parsed.keepAlive;
            request.enderecoRemoto = remote;
            const std::size_t question = request.url.find('?');
            request.caminho = urlDecode(request.url.substr(0, question));
            if (request.caminho.empty())
                request.caminho = "/";
            if (question != std::string::npos)
            {
                const std::string query = request.url.substr(question + 1);
                std::size_t start = 0;
                while (start <= query.size())
                {
                    const std::size_t end = query.find('&', start);
                    const std::string item = query.substr(start, end == std::string::npos ? std::string::npos : end - start);
                    const std::size_t equal = item.find('=');
                    const std::string key = urlDecode(item.substr(0, equal), true);
                    if (!key.empty())
                        request.consulta[key] = equal == std::string::npos ? "" : urlDecode(item.substr(equal + 1), true);
                    if (end == std::string::npos)
                        break;
                    start = end + 1;
                }
            }
            if (httpLower(request.header("content-type")).rfind("multipart/form-data", 0) == 0)
            {
                MultipartData data = parseMultipart(request.corpo, request.header("content-type"));
                request.formulario = std::move(data.fields);
                request.arquivos = std::move(data.files);
            }

            const bool isHead = request.metodo == "HEAD";
            bool keepAlive = request.manterConexao && !parando;
            Response response;
            response.configurarStreaming(
                [&](const Response &streamResponse)
                { if (!sendAll(client, responseHeaders(streamResponse, keepAlive && !stopAfterResponse, true, 0, false))) throw std::runtime_error("Cliente desconectou durante os headers do stream."); },
                [&](const std::string &chunk, bool final)
                { if (isHead) return; if (final) { if (!sendAll(client, "0\r\n\r\n")) throw std::runtime_error("Cliente desconectou ao finalizar stream."); return; } std::ostringstream size; size << std::hex << chunk.size(); if (!sendAll(client, size.str() + "\r\n") || !sendAll(client, chunk) || !sendAll(client, "\r\n")) throw std::runtime_error("Cliente desconectou durante stream."); });

            Handler handler;
            std::set<std::string> allowed = metodosPermitidos(request.caminho);
            const bool explicitOptions = localizarRota("OPTIONS", request.caminho, handler, request.parametros);
            bool found = localizarRota(request.metodo, request.caminho, handler, request.parametros);
            if (isHead && !found)
                found = localizarRota("GET", request.caminho, handler, request.parametros);
            CorsOptions currentCors;
            std::vector<Middleware> currentMiddlewares;
            {
                std::lock_guard<std::mutex> lock(mutexRotas);
                currentCors = corsOptions;
                currentMiddlewares = middlewares;
            }
            addCorsHeaders(response, currentCors, allowed);
            if (request.metodo == "OPTIONS" && !explicitOptions && (!allowed.empty() || currentCors.enabled))
            {
                response.status(204);
                if (!allowed.empty())
                    response.cabecalho("Allow", join(allowed, ", "));
                response.finalizar();
                found = false;
            }
            else if (!found)
            {
                if (!allowed.empty())
                {
                    response.status(405);
                    response.cabecalho("Allow", join(allowed, ", "));
                    response.json("{\"erro\":\"metodo nao permitido\"}");
                }
                else
                {
                    response.status(404);
                    response.json("{\"erro\":\"rota nao encontrada\"}");
                }
            }
            else
            {
                try
                {
                    std::lock_guard<std::mutex> runtimeLock(mutexRuntime);
                    bool proceed = true;
                    for (const Middleware &middleware : currentMiddlewares)
                    {
                        if (response.finished() || !middleware(request, response))
                        {
                            proceed = false;
                            break;
                        }
                    }
                    if (proceed && !response.finished())
                        handler(request, response);
                }
                catch (const std::exception &error)
                {
                    std::cerr << "[JLS API] callback/middleware falhou: " << error.what() << '\n';
                    if (!response.headersSent() && !response.finished())
                    {
                        const int status = protocolStatus(error);
                        response.status(status);
                        response.json(status == 500 ? "{\"erro\":\"erro interno da aplicacao\"}" : "{\"erro\":\"" + protocolMessage(error) + "\"}");
                    }
                }
            }
            keepAlive = keepAlive && !stopAfterResponse && !parando;
            if (response.streaming())
            {
                if (!response.finished())
                    response.finalizar();
            }
            else if (!response.filePath().empty())
            {
                const std::filesystem::path path = std::filesystem::u8path(response.filePath());
                std::error_code error;
                const std::uintmax_t size = std::filesystem::file_size(path, error);
                if (error)
                    throw std::runtime_error("Arquivo de response nao encontrado: " + path.u8string());
                if (!sendAll(client, responseHeaders(response, keepAlive, false, static_cast<std::size_t>(size), true)))
                    break;
                if (!isHead)
                {
                    std::ifstream input(path, std::ios::binary);
                    char block[64 * 1024];
                    while (input)
                    {
                        input.read(block, sizeof(block));
                        const std::streamsize count = input.gcount();
                        if (count > 0 && !sendAll(client, block, static_cast<std::size_t>(count)))
                            break;
                    }
                }
            }
            else
            {
                const std::string &body = response.conteudo();
                if (!sendAll(client, responseHeaders(response, keepAlive, false, body.size(), true)))
                    break;
                if (!isHead && response.status() != 204 && !body.empty() && !sendAll(client, body))
                    break;
            }
            if (!keepAlive)
                break;
        }
        catch (const std::exception &error)
        {
            const int status = protocolStatus(error);
            const std::string body = "{\"erro\":\"" + protocolMessage(error) + "\"}";
            Response response;
            response.status(status);
            response.json(body);
            sendAll(client, responseHeaders(response, false, false, body.size(), true));
            sendAll(client, body);
            break;
        }
    }
}

bool HttpServer::caminhoCorresponde(const std::string &route, const std::string &path, std::unordered_map<std::string, std::string> *parameters) const
{
    if (route == path)
        return true;
    if (route.find(':') == std::string::npos)
        return false;
    const auto routeParts = pathSegments(route), pathParts = pathSegments(path);
    if (routeParts.size() != pathParts.size())
        return false;
    std::unordered_map<std::string, std::string> found;
    for (std::size_t i = 0; i < routeParts.size(); ++i)
    {
        if (!routeParts[i].empty() && routeParts[i].front() == ':')
            found[routeParts[i].substr(1)] = urlDecode(pathParts[i]);
        else if (routeParts[i] != pathParts[i])
            return false;
    }
    if (parameters)
        *parameters = std::move(found);
    return true;
}

bool HttpServer::localizarRota(const std::string &method, const std::string &path, Handler &result, std::unordered_map<std::string, std::string> &parameters) const
{
    std::lock_guard<std::mutex> lock(mutexRotas);
    const std::unordered_map<std::string, Handler> *routes = nullptr;
    if (method == "GET")
        routes = &rotasGet;
    else if (method == "POST")
        routes = &rotasPost;
    else if (method == "PUT")
        routes = &rotasPut;
    else if (method == "PATCH")
        routes = &rotasPatch;
    else if (method == "DELETE")
        routes = &rotasDelete;
    else if (method == "HEAD")
        routes = &rotasHead;
    else if (method == "OPTIONS")
        routes = &rotasOptions;
    else
        return false;
    const auto exact = routes->find(path);
    if (exact != routes->end())
    {
        result = exact->second;
        return true;
    }
    for (const auto &entry : *routes)
    {
        std::unordered_map<std::string, std::string> candidate;
        if (caminhoCorresponde(entry.first, path, &candidate))
        {
            parameters = std::move(candidate);
            result = entry.second;
            return true;
        }
    }
    return false;
}

std::set<std::string> HttpServer::metodosPermitidos(const std::string &path) const
{
    std::lock_guard<std::mutex> lock(mutexRotas);
    std::set<std::string> result;
    const auto scan = [&](const std::unordered_map<std::string, Handler> &routes, const std::string &method)
    { for (const auto &entry : routes) if (caminhoCorresponde(entry.first, path)) { result.insert(method); break; } };
    scan(rotasGet, "GET");
    scan(rotasPost, "POST");
    scan(rotasPut, "PUT");
    scan(rotasPatch, "PATCH");
    scan(rotasDelete, "DELETE");
    scan(rotasHead, "HEAD");
    scan(rotasOptions, "OPTIONS");
    if (result.count("GET"))
        result.insert("HEAD");
    if (!result.empty())
        result.insert("OPTIONS");
    return result;
}

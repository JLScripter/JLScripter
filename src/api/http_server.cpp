#include "http_server.hpp"

#include <iostream>
#include <stdexcept>
#include <cstring>
#include <algorithm>
#include <cctype>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET SocketTipo;
#define SOCKET_FECHAR(s) closesocket(s)
#define SOCKET_INVALIDO INVALID_SOCKET
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/select.h>
typedef int SocketTipo;
#define SOCKET_FECHAR(s) ::close(s)
#define SOCKET_INVALIDO (-1)
#endif

namespace
{
    // Windows: pares de WSAStartup/WSACleanup para instancias multiplas.
    int contadorWinsock = 0;
    std::mutex mutexWinsock;
    std::atomic<bool> paradaGlobal{false};

    std::string paraMinusculas(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::string paraMaisculas(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return s;
    }

    std::string decodificarUrl(const std::string &texto, bool converterMais = false)
    {
        std::string resultado;
        resultado.reserve(texto.size());
        const auto hex = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        for (size_t i = 0; i < texto.size(); ++i)
        {
            if (texto[i] == '%' && i + 2 < texto.size())
            {
                const int a = hex(texto[i + 1]);
                const int b = hex(texto[i + 2]);
                if (a >= 0 && b >= 0)
                {
                    resultado.push_back(static_cast<char>((a << 4) | b));
                    i += 2;
                    continue;
                }
            }
            resultado.push_back(converterMais && texto[i] == '+' ? ' ' : texto[i]);
        }
        return resultado;
    }

    std::vector<std::string> segmentos(const std::string &caminho)
    {
        std::vector<std::string> resultado;
        size_t inicio = 1;
        while (inicio <= caminho.size())
        {
            const size_t fim = caminho.find('/', inicio);
            resultado.push_back(caminho.substr(inicio, fim == std::string::npos ? std::string::npos : fim - inicio));
            if (fim == std::string::npos) break;
            inicio = fim + 1;
        }
        return resultado;
    }

    bool enviarTudo(SocketTipo socket, const std::string &dados)
    {
        size_t enviados = 0;
        while (enviados < dados.size())
        {
            const size_t restante = dados.size() - enviados;
            const int bloco = static_cast<int>(std::min<size_t>(restante, 1024 * 1024));
            const int n = send(socket, dados.data() + enviados, bloco, 0);
            if (n <= 0) return false;
            enviados += static_cast<size_t>(n);
        }
        return true;
    }

    std::string motivoStatus(int codigo)
    {
        switch (codigo)
        {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        default:
            if (codigo >= 200 && codigo < 300) return "OK";
            if (codigo >= 300 && codigo < 400) return "Redirect";
            if (codigo >= 400 && codigo < 500) return "Client Error";
            return "Server Error";
        }
    }

    // Monta a resposta HTTP bruta a partir do objeto Response.
    std::string montarResposta(const Response &resposta)
    {
        int codigo = resposta.status();
        std::string corpo = resposta.conteudo();
        constexpr size_t maximoResposta = 16ULL * 1024ULL * 1024ULL;
        if (corpo.size() > maximoResposta)
        {
            codigo = 500;
            corpo = "Resposta excedeu o limite seguro de 16 MiB.";
        }
        const std::string tipoConteudo = resposta.ehJson()
            ? "application/json; charset=utf-8"
            : "text/plain; charset=utf-8";

        std::string bruta = "HTTP/1.1 " + std::to_string(codigo) + " " + motivoStatus(codigo) + "\r\n";
        bruta += "Content-Type: " + tipoConteudo + "\r\n";
        bruta += "Content-Length: " + std::to_string(corpo.size()) + "\r\n";
        bruta += "Connection: close\r\n";
        bruta += "Server: JLScript\r\n";
        bruta += "X-Content-Type-Options: nosniff\r\n";
        bruta += "Referrer-Policy: no-referrer\r\n";
        for (const auto &par : resposta.cabecalhos())
            bruta += par.first + ": " + par.second + "\r\n";
        bruta += "\r\n";
        bruta += corpo;
        return bruta;
    }
} // namespace

//==================================================
// Construcao e destruicao
//==================================================

HttpServer::HttpServer(int porta) : NativeObject("api"), portaServidor(porta)
{
    if (porta < 1 || porta > 65535)
        throw std::runtime_error("Porta HTTP invalida: " + std::to_string(porta) + " (use 1-65535).");
}

HttpServer::~HttpServer()
{
    parar();
}

//==================================================
// Registro de rotas
//==================================================

void HttpServer::get(const std::string &rota, Handler h)
{
    if (rota.empty() || rota[0] != '/')
        throw std::runtime_error("Rota invalida: '" + rota + "' (deve comecar com '/').");
    std::lock_guard<std::mutex> trava(mutexRotas);
    rotasGet[rota] = std::move(h);
}
void HttpServer::post(const std::string &rota, Handler h)
{
    if (rota.empty() || rota[0] != '/')
        throw std::runtime_error("Rota invalida: '" + rota + "' (deve comecar com '/').");
    std::lock_guard<std::mutex> trava(mutexRotas);
    rotasPost[rota] = std::move(h);
}
void HttpServer::put(const std::string &rota, Handler h)
{
    if (rota.empty() || rota[0] != '/')
        throw std::runtime_error("Rota invalida: '" + rota + "' (deve comecar com '/').");
    std::lock_guard<std::mutex> trava(mutexRotas);
    rotasPut[rota] = std::move(h);
}
void HttpServer::patch(const std::string &rota, Handler h)
{
    if (rota.empty() || rota[0] != '/')
        throw std::runtime_error("Rota invalida: '" + rota + "' (deve comecar com '/').");
    std::lock_guard<std::mutex> trava(mutexRotas);
    rotasPatch[rota] = std::move(h);
}
void HttpServer::remover(const std::string &rota, Handler h)
{
    if (rota.empty() || rota[0] != '/')
        throw std::runtime_error("Rota invalida: '" + rota + "' (deve comecar com '/').");
    std::lock_guard<std::mutex> trava(mutexRotas);
    rotasDelete[rota] = std::move(h);
}

//==================================================
// Ciclo de vida
//==================================================

void HttpServer::iniciar()
{
    if (ativo)
        throw std::runtime_error("Servidor HTTP ja esta em execucao na porta " + std::to_string(portaServidor) + ".");

#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(mutexWinsock);
        if (contadorWinsock == 0)
        {
            WSADATA dadosWinsock;
            if (WSAStartup(MAKEWORD(2, 2), &dadosWinsock) != 0)
                throw std::runtime_error("Falha ao inicializar Winsock.");
        }
        ++contadorWinsock;
    }
#endif

    SocketTipo ouvinte = socket(AF_INET, SOCK_STREAM, 0);
    if (ouvinte == SOCKET_INVALIDO)
    {
#ifdef _WIN32
        std::lock_guard<std::mutex> lock(mutexWinsock);
        --contadorWinsock;
        if (contadorWinsock == 0) WSACleanup();
        throw std::runtime_error("Falha ao criar socket: " + std::to_string(WSAGetLastError()));
#else
        throw std::runtime_error("Falha ao criar socket.");
#endif
    }

#ifdef _WIN32
    BOOL exclusivo = TRUE;
    setsockopt(ouvinte, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char *>(&exclusivo), sizeof(exclusivo));
#else
    int reutilizar = 1;
    setsockopt(ouvinte, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char *>(&reutilizar), sizeof(reutilizar));
#endif

    sockaddr_in endereco{};
    endereco.sin_family = AF_INET;
    // Default seguro: nunca exponha um programa JLScript na LAN sem uma API
    // futura e explicita de bind externo.
    endereco.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    endereco.sin_port = htons(static_cast<unsigned short>(portaServidor));

    if (bind(ouvinte, reinterpret_cast<const sockaddr *>(&endereco), sizeof(endereco)) == SOCKET_ERROR)
    {
        const std::string detalhe =
#ifdef _WIN32
            std::to_string(WSAGetLastError())
#else
            std::string(std::strerror(errno))
#endif
            ;
        SOCKET_FECHAR(ouvinte);
#ifdef _WIN32
        std::lock_guard<std::mutex> lock(mutexWinsock);
        --contadorWinsock;
        if (contadorWinsock == 0) WSACleanup();
#endif
        throw std::runtime_error("Falha ao vincular a porta " + std::to_string(portaServidor) +
                                 " (talvez ja esteja em uso): " + detalhe);
    }

    if (listen(ouvinte, 32) == SOCKET_ERROR)
    {
        SOCKET_FECHAR(ouvinte);
#ifdef _WIN32
        std::lock_guard<std::mutex> lock(mutexWinsock);
        --contadorWinsock;
        if (contadorWinsock == 0) WSACleanup();
#endif
        throw std::runtime_error("Falha ao escutar na porta " + std::to_string(portaServidor) + ".");
    }

    socketOuvinte = static_cast<long long>(ouvinte);
    parando = false;
    ativo = true;
    winsockLiberado = false;
    threadServidor = std::thread(&HttpServer::aceitarConexoes, this);

    std::cout << "[JLS API] Servidor HTTP ouvindo em http://127.0.0.1:" << portaServidor << "\n";
}

void HttpServer::parar()
{
    const bool estavaAtivo = ativo.exchange(false);
    if (!estavaAtivo && !threadServidor.joinable()) return;
    parando = true;

    // Fechar antes do join desbloqueia select/accept imediatamente; a thread
    // nunca fica esperando uma nova requisição para poder terminar.
    const long long ouvinte = socketOuvinte.exchange(-1);
    if (ouvinte != -1)
    {
#ifdef _WIN32
        shutdown(static_cast<SocketTipo>(ouvinte), SD_BOTH);
#else
        shutdown(static_cast<SocketTipo>(ouvinte), SHUT_RDWR);
#endif
        SOCKET_FECHAR(static_cast<SocketTipo>(ouvinte));
    }

    // Se parar() for chamado dentro de um callback (na propria thread do
    // servidor), nao pode esperar a propria thread terminar.
    const bool chamadaNaThreadServidor = threadServidor.joinable() &&
        threadServidor.get_id() == std::this_thread::get_id();
    if (threadServidor.joinable() && !chamadaNaThreadServidor)
    {
        threadServidor.join();
    }

#ifdef _WIN32
    // Uma rota pode chamar app.parar(). Nesse caso, ainda existe uma resposta
    // para enviar no socket cliente; a limpeza fica para o fim da thread.
    if (estavaAtivo && !chamadaNaThreadServidor) liberarWinsock();
#endif
}

void HttpServer::liberarWinsock()
{
#ifdef _WIN32
    if (winsockLiberado.exchange(true)) return;
    std::lock_guard<std::mutex> lock(mutexWinsock);
    if (contadorWinsock > 0 && --contadorWinsock == 0) WSACleanup();
#endif
}

int HttpServer::porta() const { return portaServidor; }
bool HttpServer::executando() const { return ativo.load(); }

void HttpServer::solicitarParada() { paradaGlobal.store(true); }
bool HttpServer::paradaSolicitada() { return paradaGlobal.load(); }
void HttpServer::limparParadaSolicitada() { paradaGlobal.store(false); }

//==================================================
// Loop de aceite
//==================================================

void HttpServer::aceitarConexoes()
{
    while (!parando)
    {
        const long long ouvinte = socketOuvinte.load();
        if (ouvinte == -1) break;
        fd_set conjunto;
        FD_ZERO(&conjunto);
        FD_SET(static_cast<SocketTipo>(ouvinte), &conjunto);

        timeval tempo{};
        tempo.tv_sec = 0;
        tempo.tv_usec = 200000; // 200ms para verificar parando()

        const int pronto = select(static_cast<int>(ouvinte) + 1, &conjunto, nullptr, nullptr, &tempo);
        if (parando)
            break;
        if (pronto <= 0)
            continue;
        if (!FD_ISSET(static_cast<SocketTipo>(ouvinte), &conjunto))
            continue;

        const SocketTipo cliente = accept(static_cast<SocketTipo>(ouvinte), nullptr, nullptr);
        if (cliente == SOCKET_INVALIDO)
            continue;

        // Atendimento sequencial: a execucao de callbacks JLScript nao e
        // segura em paralelo; o servidor processa uma conexao por vez.
        atenderConexao(static_cast<long long>(cliente));
    }
    liberarWinsock();
}

//==================================================
// Atendimento de uma conexao
//==================================================

void HttpServer::atenderConexao(long long socketCliente)
{
    const SocketTipo cliente = static_cast<SocketTipo>(socketCliente);

    // Aguarda dados com timeout de 5s.
    fd_set conjunto;
    FD_ZERO(&conjunto);
    FD_SET(cliente, &conjunto);
    timeval tempo{};
    tempo.tv_sec = 5;
    tempo.tv_usec = 0;

    constexpr size_t limiteCabecalhos = 64ULL * 1024ULL;
    constexpr size_t limiteCorpo = 16ULL * 1024ULL * 1024ULL;
    std::string requisicao;
    const int pronto = select(static_cast<int>(cliente) + 1, &conjunto, nullptr, nullptr, &tempo);
    if (pronto > 0 && FD_ISSET(cliente, &conjunto))
    {
        char buffer[8192];
        while (requisicao.size() < limiteCabecalhos)
        {
            const int lidos = recv(cliente, buffer, sizeof(buffer), 0);
            if (lidos <= 0)
                break;
            requisicao.append(buffer, static_cast<size_t>(lidos));
            if (requisicao.find("\r\n\r\n") != std::string::npos)
                break;
        }
    }

    auto responderErro = [&](int codigo, const std::string &mensagem)
    {
        Response resposta;
        resposta.status(codigo);
        resposta.json("{\"erro\":\"" + mensagem + "\"}");
        enviarTudo(cliente, montarResposta(resposta));
        SOCKET_FECHAR(cliente);
    };

    const size_t fimCabecalhos = requisicao.find("\r\n\r\n");
    if (requisicao.empty() || fimCabecalhos == std::string::npos)
    {
        responderErro(400, "requisicao vazia, incompleta ou invalida");
        return;
    }

    // Linha de requisicao: "METODO caminho HTTP/1.1"
    const size_t fimLinha = requisicao.find("\r\n");
    const std::string primeiraLinha = (fimLinha == std::string::npos)
        ? requisicao
        : requisicao.substr(0, fimLinha);

    std::string metodo, alvo;
    {
        const size_t primeiroEspaco = primeiraLinha.find(' ');
        const size_t segundoEspaco = (primeiroEspaco == std::string::npos)
            ? std::string::npos
            : primeiraLinha.find(' ', primeiroEspaco + 1);
        if (primeiroEspaco != std::string::npos)
        {
            metodo = paraMaisculas(primeiraLinha.substr(0, primeiroEspaco));
            if (segundoEspaco != std::string::npos)
                alvo = primeiraLinha.substr(primeiroEspaco + 1, segundoEspaco - primeiroEspaco - 1);
            else
                alvo = primeiraLinha.substr(primeiroEspaco + 1);
        }
    }

    // Separa cabecalhos e corpo.
    Request pedido;
    pedido.metodo = metodo;
    pedido.url = alvo;
    const size_t interrogacao = alvo.find('?');
    pedido.caminho = decodificarUrl(alvo.substr(0, interrogacao));
    if (pedido.caminho.empty()) pedido.caminho = "/";
    if (interrogacao != std::string::npos)
    {
        const std::string query = alvo.substr(interrogacao + 1);
        size_t inicio = 0;
        while (inicio <= query.size())
        {
            const size_t fim = query.find('&', inicio);
            const std::string item = query.substr(inicio, fim == std::string::npos ? std::string::npos : fim - inicio);
            const size_t igual = item.find('=');
            const std::string chave = decodificarUrl(item.substr(0, igual), true);
            const std::string valor = igual == std::string::npos ? "" : decodificarUrl(item.substr(igual + 1), true);
            if (!chave.empty()) pedido.consulta[chave] = valor;
            if (fim == std::string::npos) break;
            inicio = fim + 1;
        }
    }

    // Cabeçalhos: cada linha "Nome: valor".
    const std::string blocoCabecalhos = requisicao.substr(fimLinha + 2, fimCabecalhos - fimLinha - 2);
    size_t inicio = 0;
    while (inicio < blocoCabecalhos.size())
    {
        size_t fim = blocoCabecalhos.find("\r\n", inicio);
        if (fim == std::string::npos) fim = blocoCabecalhos.size();
        const std::string linha = blocoCabecalhos.substr(inicio, fim - inicio);
        const size_t doisPontos = linha.find(':');
        if (doisPontos != std::string::npos)
        {
            std::string nome = paraMinusculas(linha.substr(0, doisPontos));
            std::string valor = linha.substr(doisPontos + 1);
            while (!valor.empty() && (valor[0] == ' ' || valor[0] == '\t')) valor.erase(valor.begin());
            pedido.cabecalhos[nome] = valor;
        }
        if (fim == blocoCabecalhos.size()) break;
        inicio = fim + 2;
    }

    size_t tamanhoCorpo = 0;
    const auto itTamanho = pedido.cabecalhos.find("content-length");
    if (itTamanho != pedido.cabecalhos.end())
    {
        try
        {
            size_t usados = 0;
            tamanhoCorpo = std::stoull(itTamanho->second, &usados);
            if (usados != itTamanho->second.size()) throw std::invalid_argument("resto");
        }
        catch (...)
        {
            responderErro(400, "Content-Length invalido");
            return;
        }
    }
    if (tamanhoCorpo > limiteCorpo)
    {
        responderErro(413, "corpo excedeu o limite de 16 MiB");
        return;
    }
    const size_t inicioCorpo = fimCabecalhos + 4;
    while (requisicao.size() - inicioCorpo < tamanhoCorpo)
    {
        char buffer[8192];
        const size_t faltam = tamanhoCorpo - (requisicao.size() - inicioCorpo);
        const int lidos = recv(cliente, buffer, static_cast<int>(std::min<size_t>(sizeof(buffer), faltam)), 0);
        if (lidos <= 0)
        {
            responderErro(400, "corpo HTTP incompleto");
            return;
        }
        requisicao.append(buffer, static_cast<size_t>(lidos));
    }
    pedido.corpo = requisicao.substr(inicioCorpo, tamanhoCorpo);

    Response resposta;
    Handler handler;
    if (!metodo.empty() && !pedido.caminho.empty() && localizarRota(metodo, pedido.caminho, handler, pedido.parametros))
    {
        try
        {
            handler(pedido, resposta);
        }
        catch (const std::exception &e)
        {
            std::cerr << "[JLS API] callback falhou: " << e.what() << "\n";
            resposta.status(500);
            resposta.enviar("Erro interno no callback da rota.");
        }
    }
    else
    {
        resposta.status(404);
        const std::string alvoResposta = pedido.caminho.empty() ? "(vazio)" : pedido.caminho;
        const std::string m = metodo.empty() ? "(desconhecido)" : metodo;
        resposta.json("{\"erro\":\"rota nao encontrada\",\"metodo\":\"" + m + "\",\"caminho\":\"" + alvoResposta + "\"}");
    }

    const std::string bruta = montarResposta(resposta);
    enviarTudo(cliente, bruta);
    SOCKET_FECHAR(cliente);
}

bool HttpServer::localizarRota(const std::string &metodo, const std::string &caminho,
                               Handler &saida,
                               std::unordered_map<std::string, std::string> &parametros) const
{
    std::lock_guard<std::mutex> trava(mutexRotas);
    const std::unordered_map<std::string, Handler> *mapa = nullptr;
    if (metodo == "GET") mapa = &rotasGet;
    else if (metodo == "POST") mapa = &rotasPost;
    else if (metodo == "PUT") mapa = &rotasPut;
    else if (metodo == "PATCH") mapa = &rotasPatch;
    else if (metodo == "DELETE") mapa = &rotasDelete;
    else return false;

    const auto it = mapa->find(caminho);
    if (it != mapa->end())
    {
        saida = it->second;
        return true;
    }

    const auto partesCaminho = segmentos(caminho);
    for (const auto &rota : *mapa)
    {
        if (rota.first.find(':') == std::string::npos) continue;
        const auto partesRota = segmentos(rota.first);
        if (partesRota.size() != partesCaminho.size()) continue;
        std::unordered_map<std::string, std::string> candidatos;
        bool corresponde = true;
        for (size_t i = 0; i < partesRota.size(); ++i)
        {
            if (!partesRota[i].empty() && partesRota[i][0] == ':')
                candidatos[partesRota[i].substr(1)] = decodificarUrl(partesCaminho[i]);
            else if (partesRota[i] != partesCaminho[i])
            {
                corresponde = false;
                break;
            }
        }
        if (corresponde)
        {
            parametros = std::move(candidatos);
            saida = rota.second;
            return true;
        }
    }
    return false;
}

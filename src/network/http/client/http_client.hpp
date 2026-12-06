#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <utility>
#include <atomic>
#include <memory>

enum class HttpFalha { Nenhuma, Url, Conexao, Dns, Tls, Timeout, Cancelada, Corpo, Cabecalho, Redirect };

struct HttpOpcoes
{
    long timeoutMs = 5000;
    std::size_t maxResponseBytes = 16 * 1024 * 1024;
    std::size_t maxRequestBytes = 16 * 1024 * 1024;
    std::size_t maxHeaderBytes = 64 * 1024;
    bool redirects = true;
    bool sameOriginRedirects = false;
    long maxRedirects = 5;
    bool somenteHttps = false;
    bool disableProxy = false;
    std::string userAgent;
    std::shared_ptr<std::atomic<bool>> cancelamento;
};

// Resultado de uma requisicao HTTP feita pelo cliente nativo.
struct HttpResposta
{
    int status = 0;
    std::string corpo;
    std::unordered_map<std::string, std::string> cabecalhos;
    long long tempoMs = 0;
    std::string erro; // vazio = sucesso
    std::string url;
    HttpFalha falha = HttpFalha::Nenhuma;

    bool sucesso() const { return erro.empty(); }
};

// Cliente HTTP nativo da linguagem.
// Um unico backend libcurl, ja utilizado pelo download de pacotes.
// TLS usa validacao estrita e, no Windows, a trust store nativa.
class HttpClient
{
public:
    // Executa uma requisicao HTTP/HTTPS completa.
    // metodo: GET, POST, PUT, PATCH, DELETE, HEAD
    // cabecalhos: pares (nome, valor) opcionais
    // corpo: corpo opcional (usado por POST/PUT/PATCH/DELETE)
    static HttpResposta solicitar(
        const std::string &metodo,
        const std::string &url,
        const std::vector<std::pair<std::string, std::string>> &cabecalhos = {},
        const std::string &corpo = "",
        const HttpOpcoes &opcoes = {});

    static HttpResposta obter(const std::string &url);
    static HttpResposta obter(const std::string &url, std::size_t maxResponseBytes);
    static HttpResposta enviarJson(const std::string &url, const std::string &corpo);
    static HttpResposta enviar(const std::string &url, const std::string &corpo);

    // Divide a URL em partes. Retorna false se a URL for invalida.
    static bool separarUrl(
        const std::string &url,
        std::string &esquema,
        std::string &host,
        std::string &porta,
        std::string &caminho);

};

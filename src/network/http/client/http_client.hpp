#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <utility>

// Resultado de uma requisicao HTTP feita pelo cliente nativo.
struct HttpResposta
{
    int status = 0;
    std::string corpo;
    std::unordered_map<std::string, std::string> cabecalhos;
    long long tempoMs = 0;
    std::string erro; // vazio = sucesso

    bool sucesso() const { return erro.empty(); }
};

// Cliente HTTP nativo da linguagem.
// Windows: WinHTTP (dentro de #ifdef _WIN32).
// Outras plataformas: curl via subprocesso (fallback documentado).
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
        const std::string &corpo = "");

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

private:
#ifdef _WIN32
    static HttpResposta winhttpSolicitar(
        const std::string &metodo,
        const std::string &url,
        const std::vector<std::pair<std::string, std::string>> &cabecalhos,
        const std::string &corpo);
#endif
};

#include "watch_module.hpp"
#include "../../runtime/object.hpp"
#include "../../runtime/list.hpp"

#include <chrono>
#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

namespace
{
    std::string agoraIso()
    {
        const auto agora = std::chrono::system_clock::now();
        const std::time_t tempo = std::chrono::system_clock::to_time_t(agora);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &tempo);
#else
        localtime_r(&tempo, &local);
#endif
        std::ostringstream saida;
        saida << std::put_time(&local, "%Y-%m-%dT%H:%M:%S");
        return saida.str();
    }

    struct HttpResposta
    {
        int status = 0;
        std::string corpo;
        long long tempoMs = 0;
    };

    std::string minusculo(std::string texto)
    {
        std::transform(texto.begin(), texto.end(), texto.begin(), [](unsigned char caractere)
                       { return static_cast<char>(std::tolower(caractere)); });
        return texto;
    }

    std::string campoTexto(Object *objeto, const std::initializer_list<const char *> &nomes)
    {
        if (!objeto)
            return "";
        for (const char *nome : nomes)
        {
            if (objeto->existe(nome))
                return objeto->obter(nome).toString();
        }
        return "";
    }

    int campoNumero(Object *objeto, const std::initializer_list<const char *> &nomes, int padrao)
    {
        if (!objeto)
            return padrao;
        for (const char *nome : nomes)
        {
            if (objeto->existe(nome))
                return static_cast<int>(objeto->obter(nome).numero);
        }
        return padrao;
    }

    HttpResposta consultarHttps(const std::string &endereco)
    {
        if (endereco.rfind("https://", 0) != 0)
        {
            throw std::runtime_error("watch aceita apenas URLs HTTPS, por exemplo: https://api.github.com.");
        }
#ifdef _WIN32
        const auto inicio = std::chrono::steady_clock::now();
        const int tamanho = MultiByteToWideChar(CP_UTF8, 0, endereco.c_str(), -1, nullptr, 0);
        std::wstring url(tamanho, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, endereco.c_str(), -1, url.data(), tamanho);

        wchar_t host[512]{};
        wchar_t caminho[4096]{};
        wchar_t extra[4096]{};
        URL_COMPONENTS partes{};
        partes.dwStructSize = sizeof(partes);
        partes.lpszHostName = host;
        partes.dwHostNameLength = 511;
        partes.lpszUrlPath = caminho;
        partes.dwUrlPathLength = 4095;
        partes.lpszExtraInfo = extra;
        partes.dwExtraInfoLength = 4095;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &partes))
            throw std::runtime_error("URL HTTPS invalida.");

        HINTERNET sessao = WinHttpOpen(L"JLScript Watch/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!sessao)
            throw std::runtime_error("Nao foi possivel iniciar a conexao HTTPS.");
        HINTERNET conexao = WinHttpConnect(sessao, std::wstring(host, partes.dwHostNameLength).c_str(), partes.nPort, 0);
        std::wstring rota(caminho, partes.dwUrlPathLength);
        rota += std::wstring(extra, partes.dwExtraInfoLength);
        if (rota.empty())
            rota = L"/";
        HINTERNET requisicao = conexao ? WinHttpOpenRequest(conexao, L"GET", rota.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        if (!requisicao || !WinHttpSendRequest(requisicao, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(requisicao, nullptr))
        {
            if (requisicao)
                WinHttpCloseHandle(requisicao);
            if (conexao)
                WinHttpCloseHandle(conexao);
            WinHttpCloseHandle(sessao);
            throw std::runtime_error("Falha ao consultar a fonte HTTPS.");
        }

        DWORD status = 0;
        DWORD tamanhoStatus = sizeof(status);
        WinHttpQueryHeaders(requisicao, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &tamanhoStatus, WINHTTP_NO_HEADER_INDEX);
        std::string corpo;
        DWORD disponivel = 0;
        while (WinHttpQueryDataAvailable(requisicao, &disponivel) && disponivel > 0 && corpo.size() < 65536)
        {
            std::string bloco(disponivel, '\0');
            DWORD lido = 0;
            if (!WinHttpReadData(requisicao, bloco.data(), disponivel, &lido))
                break;
            corpo.append(bloco.data(), lido);
        }
        WinHttpCloseHandle(requisicao);
        WinHttpCloseHandle(conexao);
        WinHttpCloseHandle(sessao);
        const auto fim = std::chrono::steady_clock::now();
        return {static_cast<int>(status), corpo, std::chrono::duration_cast<std::chrono::milliseconds>(fim - inicio).count()};
#else
        throw std::runtime_error("Consulta HTTPS do #watch ainda nao foi implementada neste sistema operacional.");
#endif
    }

    Value resposta(const std::string &tipo, const std::vector<Value> &argumentos)
    {
        if (argumentos.size() != 1 && tipo != "comparar")
        {
            throw std::runtime_error("watch." + tipo + " espera uma consulta ou um objeto de configuracao.");
        }

        auto *resultado = new Object();
        auto *dados = new Object();
        auto *mudancas = new List();

        dados->definir("tipo", Value::fromString(tipo));
        if (!argumentos.empty())
        {
            if (argumentos[0].tipo == ValueType::OBJECT && argumentos[0].objeto)
            {
                for (const auto &[chave, valor] : argumentos[0].objeto->itens())
                    dados->definir(chave, valor);
            }
            else
            {
                dados->definir("consulta", Value::fromString(argumentos[0].toString()));
            }
        }

        resultado->definir("sucesso", Value::fromBoolean(true));
        resultado->definir("dados", Value::fromObject(dados));
        resultado->definir("alterado", Value::fromBoolean(false));
        resultado->definir("mudancas", Value::fromLista(mudancas));
        resultado->definir("ultimaAtualizacao", Value::fromString(agoraIso()));
        resultado->definir("fonte", Value::fromString("monitoramento configurado"));
        resultado->definir("tempoResposta", Value::fromString("0ms"));
        resultado->definir("estado", Value::fromString("aguardando conector de fonte"));

        // Site e API possuem consulta HTTPS nativa. Objetos permitem filtros locais.
        if (tipo == "site" || tipo == "api")
        {
            Object *configuracao = (!argumentos.empty() && argumentos[0].tipo == ValueType::OBJECT) ? argumentos[0].objeto : nullptr;
            const std::string consulta = configuracao
                                             ? campoTexto(configuracao, {"url", "site", "endereco", "endpoint"})
                                             : (!argumentos.empty() ? argumentos[0].toString() : "");
            if (consulta.empty())
                throw std::runtime_error("watch." + tipo + " precisa de uma URL HTTPS.");
            const HttpResposta http = consultarHttps(consulta);
            dados->definir("statusHttp", Value::fromNumber(http.status));
            dados->definir("conteudo", Value::fromString(http.corpo));
            dados->definir("bytes", Value::fromNumber(static_cast<double>(http.corpo.size())));

            const std::string filtro = campoTexto(configuracao, {"filtro", "contem", "contains", "filter"});
            if (!filtro.empty())
            {
                const std::string conteudoNormalizado = minusculo(http.corpo);
                const std::string filtroNormalizado = minusculo(filtro);
                std::size_t posicao = conteudoNormalizado.find(filtroNormalizado);
                int ocorrencias = 0;
                for (std::size_t inicio = posicao; inicio != std::string::npos; inicio = conteudoNormalizado.find(filtroNormalizado, inicio + filtroNormalizado.size()))
                    ++ocorrencias;
                const int limite = std::max(50, std::min(campoNumero(configuracao, {"limite", "limit"}, 500), 5000));
                const std::string trecho = posicao == std::string::npos ? "" : http.corpo.substr(posicao, static_cast<std::size_t>(limite));
                dados->definir("filtro", Value::fromString(filtro));
                dados->definir("encontrado", Value::fromBoolean(posicao != std::string::npos));
                dados->definir("ocorrencias", Value::fromNumber(ocorrencias));
                dados->definir("filtrado", Value::fromString(trecho));
            }
            resultado->definir("sucesso", Value::fromBoolean(http.status >= 200 && http.status < 400));
            resultado->definir("fonte", Value::fromString(consulta));
            resultado->definir("tempoResposta", Value::fromString(std::to_string(http.tempoMs) + "ms"));
            resultado->definir("estado", Value::fromString("atualizado"));
        }
        return Value::fromObject(resultado);
    }

    void adicionar(Module *modulo, const std::string &portugues, const std::string &ingles, const std::string &tipo)
    {
        auto consulta = [tipo](const std::vector<Value> &argumentos) -> Value
        { return resposta(tipo, argumentos); };
        modulo->definirNativo(portugues, consulta);
        modulo->definirNativo(ingles, consulta);
    }
}

Module *WatchModule::criar()
{
    auto *modulo = new Module("watch");
    adicionar(modulo, "site", "site", "site");
    adicionar(modulo, "noticias", "news", "noticias");
    adicionar(modulo, "cripto", "crypto", "cripto");
    adicionar(modulo, "acao", "stock", "acao");
    adicionar(modulo, "api", "api", "api");
    adicionar(modulo, "produto", "product", "produto");
    adicionar(modulo, "github", "github", "github");
    adicionar(modulo, "youtube", "youtube", "youtube");
    adicionar(modulo, "rss", "rss", "rss");
    adicionar(modulo, "pesquisa", "search", "pesquisa");
    adicionar(modulo, "comparar", "compare", "comparar");
    for (const auto &nome : {"instagram", "facebook", "x", "reddit", "discord", "telegram"})
    {
        modulo->definirNativo(nome, [nome](const std::vector<Value> &argumentos) -> Value
                              { return resposta(nome, argumentos); });
    }
    return modulo;
}

Value WatchModule::consultarHttp(const std::string &url)
{
    return resposta("api", {Value::fromString(url)});
}

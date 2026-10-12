#include "std/watch/watch_module.hpp"
#include "network/http/client/http_client.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/list.hpp"

#include <chrono>
#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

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
        HttpResposta respostaHttp = HttpClient::obter(endereco);
        if (!respostaHttp.sucesso())
            throw std::runtime_error("Falha ao consultar a fonte HTTPS: " + respostaHttp.erro);
        return respostaHttp;
    }

    Value resposta(const std::string &tipo, const std::vector<Value> &argumentos)
    {
        if (argumentos.size() != 1)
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

        Object *configuracao = argumentos[0].tipo == ValueType::OBJECT ? argumentos[0].objeto : nullptr;
        const std::string consulta = configuracao
                                         ? campoTexto(configuracao, {"url", "site", "endereco", "endpoint"})
                                         : argumentos[0].toString();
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
    adicionar(modulo, "api", "api", "api");
    return modulo;
}

Value WatchModule::consultarHttp(const std::string &url)
{
    return resposta("api", {Value::fromString(url)});
}

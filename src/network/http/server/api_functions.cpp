#include "network/http/server/api_functions.hpp"

#include "network/http/server/http_server.hpp"
#include "network/http/client/http_client.hpp"
#include "runtime/core/object.hpp"
#include "std/common/module_utils.hpp"

#include <stdexcept>
#include <string>
#include <utility>

Value criarApiValor(int porta)
{
    return Value::fromNative(std::make_shared<HttpServer>(porta));
}

Value criarApiValor(int porta, const std::string &host)
{
    return Value::fromNative(std::make_shared<HttpServer>(porta, host));
}

namespace
{
    // Converte o resultado bruto do HttpClient em um objeto JLScript.
    Value resultadoParaValor(const HttpResposta &http)
    {
        auto *resultado = new Object();
        resultado->definir("sucesso", Value::fromBoolean(http.sucesso()));
        resultado->definir("ok", Value::fromBoolean(http.sucesso() && http.status >= 200 && http.status < 300));
        resultado->definir("status", Value::fromNumber(http.status));
        resultado->definir("corpo", Value::fromString(http.corpo));
        resultado->definir("conteudo", Value::fromString(http.corpo));
        resultado->definir("tempoMs", Value::fromNumber(static_cast<double>(http.tempoMs)));
        resultado->definir("bytes", Value::fromNumber(static_cast<double>(http.corpo.size())));
        const Value binary = Value::fromBytes(std::vector<std::uint8_t>(http.corpo.begin(), http.corpo.end()));
        resultado->definir("bodyBytes", binary);
        resultado->definir("dadosBinarios", binary);
        resultado->definir("erro", Value::fromString(http.erro));

        auto *cabecalhos = new Object();
        for (const auto &par : http.cabecalhos)
            cabecalhos->definir(par.first, Value::fromString(par.second));
        resultado->definir("cabecalhos", Value::fromObject(cabecalhos));

        return Value::fromObject(resultado);
    }
} // namespace

Value consultarUrlValor(const std::string &url)
{
    return resultadoParaValor(HttpClient::obter(url));
}

Value requisicaoValor(const std::string &metodo,
                      const std::string &url,
                      const Value &corpo,
                      const Value &cabecalhos)
{
    std::string corpoTexto;
    if (corpo.tipo == ValueType::OBJECT && corpo.objeto)
        corpoTexto = corpo.toJson();
    else if (corpo.tipo == ValueType::STRING)
        corpoTexto = corpo.texto;
    else if (corpo.tipo == ValueType::BYTES)
        corpoTexto = ModuleUtils::dadosBrutos(corpo, "api.requisitar");

    std::vector<std::pair<std::string, std::string>> paresCabecalhos;
    if (cabecalhos.tipo == ValueType::OBJECT && cabecalhos.objeto)
    {
        for (const auto &par : cabecalhos.objeto->itens())
            paresCabecalhos.emplace_back(par.first, par.second.toString());
    }

    return resultadoParaValor(HttpClient::solicitar(metodo, url, paresCabecalhos, corpoTexto));
}

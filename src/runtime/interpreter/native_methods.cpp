#include "runtime/interpreter/interpreter.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "network/http/server/http_server.hpp"
#include "network/http/server/request_object.hpp"
#include "network/http/server/response_object.hpp"
#include "network/http/server/uploaded_file.hpp"
#include "std/json/json_parser.hpp"
#include <algorithm>
#include <cctype>
#include <stdexcept>

Value Interpreter::visitarMethodCall(
    MethodCallNode *node)
{
    Value objeto =
        visitar(node->objeto);

    if (objeto.tipo == ValueType::BYTES && objeto.bytes)
        return objeto.bytes->executarMetodoNomeado(node->metodo,
            avaliarArgumentos(node->argumentos, node->argumentosNomeados));

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo &&
        objeto.nativo->possuiMetodo(node->metodo))
    {
        return objeto.nativo->executarMetodoNomeado(
            node->metodo, avaliarArgumentos(node->argumentos, node->argumentosNomeados));
    }

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->tipo() == "timer")
    {
        auto timer = std::dynamic_pointer_cast<TimerHandle>(objeto.nativo);
        if (!timer)
            throw std::runtime_error("Timer inválido.");
        if ((node->metodo == "cancelar" || node->metodo == "cancel") && node->argumentos.empty())
        {
            timer->cancelar();
            return Value::null();
        }
        throw std::runtime_error("Timer aceita apenas cancelar()/cancel().");
    }

    if (objeto.tipo == ValueType::MODULE && objeto.modulo)
    {
        CallArguments argumentos = avaliarArgumentos(node->argumentos, node->argumentosNomeados);

        if (objeto.modulo->existeNativo(node->metodo))
            return objeto.modulo->executarNativo(node->metodo, argumentos);

        Value membro = objeto.modulo->obter(node->metodo);
        if (membro.tipo != ValueType::FUNCTION)
            throw std::runtime_error("Membro da biblioteca nao e uma funcao: " + node->metodo);

        return executarFunctionValue(membro.funcao, argumentos);
    }

    if (!node->argumentosNomeados.empty())
        throw std::runtime_error("ArgumentError: o método '" + node->metodo +
                                 "' não declara argumentos nomeados.");

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->tipo() == "api")
    {
        auto servidor = std::dynamic_pointer_cast<HttpServer>(objeto.nativo);
        if (!servidor)
            throw std::runtime_error("Servidor API invalido.");

        if (node->metodo == "iniciar" || node->metodo == "listen")
        {
            servidor->iniciar();
            registrarServidor(servidor);
            return Value::null();
        }

        if (node->metodo == "parar" || node->metodo == "stop")
        {
            servidor->parar();
            return Value::null();
        }

        if (node->metodo == "usar" || node->metodo == "use")
        {
            if (node->argumentos.size() != 1)
                throw std::runtime_error("app.use(callback) espera uma funcao middleware.");
            Value callback = visitar(node->argumentos[0]);
            if (callback.tipo != ValueType::FUNCTION)
                throw std::runtime_error("app.use(callback) espera uma funcao.");
            servidor->usar([this, callback](const Request &pedido, Response &resposta)
                           {
                bool avancou = false;
                auto *proximo = new Module("http.next");
                proximo->definirNativo("__call", [&avancou](const std::vector<Value> &argumentos)
                {
                    if (!argumentos.empty()) throw std::runtime_error("next() nao recebe argumentos.");
                    if (avancou) throw std::runtime_error("Middleware chamou next() mais de uma vez.");
                    avancou = true;
                    return Value::null();
                });
                std::vector<Value> argumentos{
                    Value::fromNative(std::make_shared<RequestObject>(pedido)),
                    Value::fromNative(std::make_shared<ResponseObject>(resposta)),
                    Value::fromModule(proximo)};
                executarFunctionValue(callback.funcao, argumentos);
                return avancou && !resposta.finished(); });
            return Value::null();
        }

        if (node->metodo == "cors")
        {
            if (node->argumentos.size() != 1)
                throw std::runtime_error("app.cors(config) espera um objeto.");
            Value valor = visitar(node->argumentos[0]);
            if (valor.tipo != ValueType::OBJECT || !valor.objeto)
                throw std::runtime_error("app.cors(config) espera um objeto.");
            HttpServer::CorsOptions opcoes;
            Object *config = valor.objeto;
            if (config->existe("origin"))
                opcoes.origin = config->obter("origin").toString();
            else if (config->existe("origem"))
                opcoes.origin = config->obter("origem").toString();
            const auto lerLista = [&](const std::string &ingles, const std::string &portugues, std::vector<std::string> &destino)
            {
                Value lista;
                if (config->existe(ingles))
                    lista = config->obter(ingles);
                else if (config->existe(portugues))
                    lista = config->obter(portugues);
                else
                    return;
                if (lista.tipo != ValueType::LISTA || !lista.lista)
                    throw std::runtime_error("CORS '" + ingles + "' precisa ser uma lista.");
                for (const Value &item : lista.lista->valores)
                    destino.push_back(item.toString());
            };
            lerLista("methods", "metodos", opcoes.methods);
            lerLista("headers", "cabecalhos", opcoes.headers);
            if (config->existe("credentials"))
                opcoes.credentials = config->obter("credentials").verdadeiro();
            else if (config->existe("credenciais"))
                opcoes.credentials = config->obter("credenciais").verdadeiro();
            if (config->existe("maxAge"))
                opcoes.maxAge = static_cast<int>(config->obter("maxAge").numero);
            servidor->cors(std::move(opcoes));
            return Value::null();
        }

        if (node->metodo == "get" || node->metodo == "pegar" ||
            node->metodo == "post" || node->metodo == "postar" ||
            node->metodo == "put" || node->metodo == "atualizar" ||
            node->metodo == "patch" || node->metodo == "modificar" ||
            node->metodo == "delete" || node->metodo == "remover" ||
            node->metodo == "head" || node->metodo == "options" || node->metodo == "opcoes")
        {
            if (node->argumentos.size() < 2)
                throw std::runtime_error("Rota espera caminho e pelo menos um callback.");
            Value rota = visitar(node->argumentos[0]);
            std::vector<Value> callbacks;
            for (size_t i = 1; i < node->argumentos.size(); ++i)
            {
                Value callback = visitar(node->argumentos[i]);
                if (callback.tipo != ValueType::FUNCTION)
                    throw std::runtime_error("Rota espera caminho seguido apenas por funcoes.");
                callbacks.push_back(callback);
            }
            if (rota.tipo != ValueType::STRING)
                throw std::runtime_error("Rota espera caminho de texto.");

            // O callback e uma funcao JLScript: ao receber uma requisicao,
            // o servidor cria os objetos Request/Response e executa a
            // funcao dentro do interpretador (executarFunctionValue).
            // Nota: o servidor atende conexoes em thread propria; a funcao
            // permanece viva enquanto o escopo do script existir, e o
            // servidor e destruido (e a thread encerrada) junto com ele.
            HttpServer::Handler handler = [this, callbacks](const Request &pedido, Response &resposta)
            {
                const Value requisicao = Value::fromNative(std::make_shared<RequestObject>(pedido));
                const Value respostaValor = Value::fromNative(std::make_shared<ResponseObject>(resposta));
                for (size_t i = 0; i < callbacks.size(); ++i)
                {
                    if (resposta.finished())
                        break;
                    const bool middlewareRota = i + 1 < callbacks.size();
                    if (!middlewareRota)
                    {
                        executarFunctionValue(callbacks[i].funcao, std::vector<Value>{requisicao, respostaValor});
                        break;
                    }
                    bool avancou = false;
                    auto *proximo = new Module("http.next.route");
                    proximo->definirNativo("__call", [&avancou](const std::vector<Value> &args)
                                           {
                        if (!args.empty()) throw std::runtime_error("next() nao recebe argumentos.");
                        if (avancou) throw std::runtime_error("Middleware de rota chamou next() mais de uma vez.");
                        avancou = true;
                        return Value::null(); });
                    executarFunctionValue(callbacks[i].funcao, std::vector<Value>{requisicao, respostaValor, Value::fromModule(proximo)});
                    if (!avancou)
                        break;
                }
            };

            if (node->metodo == "get" || node->metodo == "pegar")
                servidor->get(rota.texto, handler);
            else if (node->metodo == "post" || node->metodo == "postar")
                servidor->post(rota.texto, handler);
            else if (node->metodo == "put" || node->metodo == "atualizar")
                servidor->put(rota.texto, handler);
            else if (node->metodo == "patch" || node->metodo == "modificar")
                servidor->patch(rota.texto, handler);
            else if (node->metodo == "head")
                servidor->head(rota.texto, handler);
            else if (node->metodo == "options" || node->metodo == "opcoes")
                servidor->options(rota.texto, handler);
            else
                servidor->remover(rota.texto, handler);
            return Value::null();
        }
    }

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->tipo() == "request")
    {
        auto requisicao = std::dynamic_pointer_cast<RequestObject>(objeto.nativo);
        if (!requisicao)
            throw std::runtime_error("Objeto Request invalido.");

        if ((node->metodo == "body" || node->metodo == "corpo") && node->argumentos.empty())
            return Value::fromString(requisicao->obter().body());
        if ((node->metodo == "metodo" || node->metodo == "method") && node->argumentos.empty())
            return Value::fromString(requisicao->obter().metodo);
        if ((node->metodo == "caminho" || node->metodo == "path") && node->argumentos.empty())
            return Value::fromString(requisicao->obter().caminho);
        if ((node->metodo == "url" || node->metodo == "urlOriginal" || node->metodo == "originalUrl") && node->argumentos.empty())
            return Value::fromString(requisicao->obter().originalUrl());
        if ((node->metodo == "header" || node->metodo == "cabecalho") && node->argumentos.size() == 1)
            return Value::fromString(requisicao->obter().header(visitar(node->argumentos[0]).toString()));
        if ((node->metodo == "param" || node->metodo == "parametro") && node->argumentos.size() == 1)
            return Value::fromString(requisicao->obter().param(visitar(node->argumentos[0]).toString()));
        if ((node->metodo == "query" || node->metodo == "consulta") && node->argumentos.size() == 1)
            return Value::fromString(requisicao->obter().query(visitar(node->argumentos[0]).toString()));
        if ((node->metodo == "json" || node->metodo == "corpoJson") && node->argumentos.empty())
        {
            const Request &pedido = requisicao->obter();
            const std::string tipo = pedido.header("content-type");
            std::string tipoBase = tipo.substr(0, tipo.find(';'));
            std::transform(tipoBase.begin(), tipoBase.end(), tipoBase.begin(),
                           [](unsigned char c)
                           { return static_cast<char>(std::tolower(c)); });
            while (!tipoBase.empty() && std::isspace(static_cast<unsigned char>(tipoBase.back())))
                tipoBase.pop_back();
            if (tipoBase != "application/json")
                throw std::runtime_error("HTTP:415:req.json() exige Content-Type application/json.");
            if (pedido.corpo.empty())
                return Value::null();
            try
            {
                return jsonParsear(pedido.corpo);
            }
            catch (const std::exception &e)
            {
                throw std::runtime_error(std::string("HTTP:400:") + e.what());
            }
        }
        if (node->metodo == "form" && node->argumentos.size() == 1)
            return Value::fromString(requisicao->obter().form(visitar(node->argumentos[0]).toString()));
        if ((node->metodo == "file" || node->metodo == "arquivo") && node->argumentos.size() == 1)
        {
            auto arquivo = requisicao->obter().file(visitar(node->argumentos[0]).toString());
            return arquivo ? Value::fromNative(arquivo) : Value::null();
        }
        if ((node->metodo == "files" || node->metodo == "arquivos") && node->argumentos.empty())
        {
            auto *lista = new List();
            for (const auto &arquivo : requisicao->obter().files())
                lista->adicionar(Value::fromNative(arquivo));
            return Value::fromLista(lista);
        }
        if ((node->metodo == "remoteAddress" || node->metodo == "enderecoRemoto") && node->argumentos.empty())
            return Value::fromString(requisicao->obter().enderecoRemoto);
        throw std::runtime_error("Metodo invalido no objeto Request: " + node->metodo);
    }

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->tipo() == "response")
    {
        auto resposta = std::dynamic_pointer_cast<ResponseObject>(objeto.nativo);
        if (!resposta)
            throw std::runtime_error("Objeto Response invalido.");

        if ((node->metodo == "enviar" || node->metodo == "send") && node->argumentos.size() == 1)
        {
            resposta->obter().enviar(visitar(node->argumentos[0]).toString());
            return Value::null();
        }
        if (node->metodo == "json" && node->argumentos.size() == 1)
        {
            resposta->obter().json(visitar(node->argumentos[0]).toJson());
            return Value::null();
        }
        if (node->metodo == "status" && node->argumentos.size() == 1)
        {
            resposta->obter().status(static_cast<int>(visitar(node->argumentos[0]).numero));
            return Value::null();
        }
        if (node->metodo == "status" && node->argumentos.empty())
        {
            return Value::fromNumber(resposta->obter().status());
        }
        if ((node->metodo == "cabecalho" || node->metodo == "header") && node->argumentos.size() == 2)
        {
            const std::string nome = visitar(node->argumentos[0]).toString();
            const std::string valor = visitar(node->argumentos[1]).toString();
            resposta->obter().cabecalho(nome, valor);
            return Value::null();
        }
        if (node->metodo == "stream" && node->argumentos.size() == 1)
        {
            resposta->obter().stream(visitar(node->argumentos[0]).toString());
            return Value::null();
        }
        if ((node->metodo == "file" || node->metodo == "arquivo") && node->argumentos.size() == 1)
        {
            resposta->obter().arquivo(visitar(node->argumentos[0]).toString());
            return Value::null();
        }
        if ((node->metodo == "end" || node->metodo == "finalizar") && node->argumentos.empty())
        {
            resposta->obter().finalizar();
            return Value::null();
        }
        throw std::runtime_error("Metodo invalido no objeto Response: " + node->metodo);
    }

    if (objeto.tipo == ValueType::LISTA)
    {
        if (node->metodo == "tamanho")
        {
            return Value::fromNumber(
                objeto.lista->tamanho());
        }

        else if (node->metodo == "adicionar")
        {
            if (node->argumentos.size() != 1)
            {
                throw std::runtime_error(
                    "adicionar() espera 1 argumento.");
            }

            objeto.lista->adicionar(
                visitar(node->argumentos[0]));

            return Value();
        }
        else if (node->metodo == "inserir")
        {
            if (node->argumentos.size() != 2)
            {
                throw std::runtime_error(
                    "inserir() espera 2 argumentos.");
            }

            int indice = static_cast<int>(
                visitar(node->argumentos[0]).numero);

            indice--; // JLScript começa em 1

            Value valor =
                visitar(node->argumentos[1]);

            objeto.lista->inserir(
                indice,
                valor);

            return Value();
        }

        // =============================
        // removerEm(indice)
        // =============================
        else if (node->metodo == "removerEm")
        {
            if (node->argumentos.size() != 1)
            {
                throw std::runtime_error(
                    "removerEm() espera 1 argumento.");
            }

            int indice = static_cast<int>(
                visitar(node->argumentos[0]).numero);

            indice--;

            objeto.lista->removerEm(
                indice);

            return Value();
        }

        // =============================
        // limpar()
        // =============================
        else if (node->metodo == "limpar")
        {
            objeto.lista->limpar();

            return Value();
        }
    }

    throw std::runtime_error(
        "Método '" +
        node->metodo +
        "' não existe.");
}

Value Interpreter::visitarMember(MemberNode *node)
{
    const Value objeto = visitar(node->objeto);
    if (objeto.tipo == ValueType::BYTES && objeto.bytes)
        return objeto.bytes->obterPropriedade(node->nome);
    if (objeto.tipo == ValueType::MODULE && objeto.modulo)
        return objeto.modulo->obter(node->nome);
    if (objeto.tipo == ValueType::OBJECT && objeto.objeto)
        return objeto.objeto->obter(node->nome);
    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->possuiPropriedade(node->nome))
        return objeto.nativo->obterPropriedade(node->nome);
    throw std::runtime_error("Propriedade '" + node->nome + "' nao existe.");
}


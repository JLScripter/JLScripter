#include "interpreter.hpp"

#include "../runtime/builtin.hpp"
#include "../runtime/function.hpp"
#include "../api/http_server.hpp"
#include "../api/request_object.hpp"
#include "../api/response_object.hpp"
#include "../runtime/list.hpp"
#include "../runtime/object.hpp"
#include "../runtime/module.hpp"
#include "../std/math/math_module.hpp"
#include "../std/system/system_module.hpp"
#include "../std/whatsapp/whatsapp_module.hpp"
#include "../std/watch/watch_module.hpp"
#include "../std/api/api_module.hpp"
#include "../std/json/json_module.hpp"
#include "../std/time/duration.hpp"
#include "../std/time/time_module.hpp"
#include "../std/connector/connector_module.hpp"
#include "../std/mobile/mobile_module.hpp"
#include "../std/file/file_module.hpp"
#include "../std/env/env_module.hpp"
#include "../std/log/log_module.hpp"
#include "../std/csv/csv_module.hpp"
#include "../std/database/database_module.hpp"
#include "../std/crypto/crypto_module.hpp"
#include "../std/compress/compress_module.hpp"
#include "../std/xml/xml_module.hpp"
#include "../std/process/process_module.hpp"
#include "../std/net/net_module.hpp"
#include "../std/thread/thread_module.hpp"
#include "../std/test/test_module.hpp"
#include "../std/cli/cli_module.hpp"
#include "../std/email/email_module.hpp"
#include "../std/image/image_module.hpp"
#include "../std/audio/audio_module.hpp"
#include "../std/style/style_module.hpp"
#include "../std/style/style_object.hpp"
#include "../std/ui/ui_module.hpp"
#include "../std/ui/ui_element.hpp"
#include "../std/compiler/compiler_module.hpp"
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"

#include <cmath>
#include <stdexcept>
#include <iostream>
#include <vector>
#include <string>
#include <set>
#include <cctype>
#include <chrono>
#include <thread>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

static bool compararValores(const Value &a, const Value &b)
{
    if (a.tipo != b.tipo)
        return false;

    switch (a.tipo)
    {
    case ValueType::NUMBER:
        return a.numero == b.numero;

    case ValueType::DURATION:
        return a.duracaoMs == b.duracaoMs;

    case ValueType::STRING:
        return a.texto == b.texto;

    case ValueType::BOOLEAN:
        return a.booleano == b.booleano;

    case ValueType::NULL_VALUE:
        return true;

    default:
        return a.toString() == b.toString();
    }
}

static const char *nomeTipo(ValueType tipo)
{
    switch (tipo)
    {
    case ValueType::NULL_VALUE:
        return "null";
    case ValueType::VOID:
        return "sem retorno";
    case ValueType::NUMBER:
        return "numero";
    case ValueType::DURATION:
        return "duracao";
    case ValueType::STYLE_LENGTH:
        return "medida de estilo";
    case ValueType::STRING:
        return "texto";
    case ValueType::BOOLEAN:
        return "booleano";
    case ValueType::LISTA:
        return "lista";
    case ValueType::OBJECT:
        return "objeto";
    case ValueType::FUNCTION:
        return "funcao";
    case ValueType::MODULE:
        return "modulo";
    case ValueType::NATIVE_OBJECT:
        return "nativo";
    }
    return "desconhecido";
}

// Operacoes aritmeticas e de comparacao so aceitam numeros. Antes, valores
// de outro tipo eram usados como 0.0 silenciosamente ("abc" - 2 dava -2).
static double exigirNumero(const Value &valor, const char *operador)
{
    if (valor.tipo != ValueType::NUMBER)
        throw std::runtime_error(
            std::string("Operador '") + operador + "' espera numeros, mas recebeu " + nomeTipo(valor.tipo) + ".");
    return valor.numero;
}

Interpreter::Interpreter()
{
    escopoAtual = &global;

    Builtin::iniciar();

    // `system` permanece disponível globalmente por compatibilidade com o
    // runtime; o alias duplicado `sistema` foi removido.
    global.definir("system", Value::fromModule(SystemModule::criar()));

    Module *tempo = TimeModule::criar(tempoRuntime, [this](Function *callback)
                                      {
        const std::shared_ptr<Function> persistente = callback->capturarClosure(&global);
        return [this, persistente] { executarFunctionValue(persistente.get(), std::vector<Value>{}); }; });
    global.definir("tempo", Value::fromModule(tempo));
    global.definir("time", Value::fromModule(tempo));
}

void Interpreter::adotarNos(std::vector<std::unique_ptr<ASTNode>> nodes)
{
    astNodes.reserve(astNodes.size() + nodes.size());
    for (auto& node : nodes) astNodes.push_back(std::move(node));
}
Value Interpreter::executar(std::vector<ASTNode *> arvore, const std::string& sourceName)
{
    TimeRuntime::limparParadaSolicitada();
    bool pushedSource = false;
    if (!sourceName.empty() && sourceName.front() != '<')
    {
        std::error_code error;
        std::filesystem::path sourcePath = std::filesystem::absolute(std::filesystem::u8path(sourceName), error);
        if (!error) sourcePath = std::filesystem::weakly_canonical(sourcePath, error);
        if (!error)
        {
            sourceStack.push_back(sourcePath);
            pushedSource = true;
        }
    }
    Value ultimo = Value::null();
    try
    {
        for (ASTNode *node : arvore)
        {
            if (TimeRuntime::paradaFoiSolicitada()) break;
            ultimo = visitar(node);
        }
    }
    catch (...)
    {
        if (pushedSource) sourceStack.pop_back();
        throw;
    }
    if (pushedSource) sourceStack.pop_back();
    return ultimo;
}
Value Interpreter::visitar(ASTNode *node)
{

    switch (node->tipo)
    {

    case NodeType::NUMBER:
        return visitarNumber(
            static_cast<NumberNode *>(node));

    case NodeType::DURATION:
        return visitarDuration(static_cast<DurationNode *>(node));
    case NodeType::STYLE_LENGTH:
        return visitarStyleLength(static_cast<StyleLengthNode *>(node));

    case NodeType::STRING:
        return visitarString(
            static_cast<StringNode *>(node));

    case NodeType::BOOLEAN:
        return visitarBoolean(
            static_cast<BooleanNode *>(node));

    case NodeType::LIST:
        return visitarList(
            static_cast<ListNode *>(node));

    case NodeType::OBJECT:
        return visitarObject(
            static_cast<ObjectNode *>(node));

    case NodeType::UI_ELEMENT:
        return visitarUIElement(static_cast<UIElementNode *>(node));

    case NodeType::INDEX:
        return visitarIndex(
            static_cast<IndexNode *>(node));

    case NodeType::METHOD_CALL:
        return visitarMethodCall(
            static_cast<MethodCallNode *>(node));

    case NodeType::MEMBER:
        return visitarMember(
            static_cast<MemberNode *>(node));

    case NodeType::NULL_NODE:
        return visitarNull(
            static_cast<NullNode *>(node));

    case NodeType::IDENTIFIER:
        return visitarIdentifier(
            static_cast<IdentifierNode *>(node));

    case NodeType::VARIABLE:
        return visitarVariable(
            static_cast<VariableNode *>(node));

    case NodeType::BINARY:
        return visitarBinary(
            static_cast<BinaryNode *>(node));

    case NodeType::UNARY:
        return visitarUnary(
            static_cast<UnaryNode *>(node));

    case NodeType::BLOCK:
        return visitarBlock(
            static_cast<BlockNode *>(node));

    case NodeType::IF:
        return visitarIf(
            static_cast<IfNode *>(node));

    case NodeType::WHILE:
        return visitarWhile(
            static_cast<WhileNode *>(node));

    case NodeType::FOR:
        return visitarFor(
            static_cast<ForNode *>(node));

    case NodeType::RETURN:
        return visitarReturn(
            static_cast<ReturnNode *>(node));

    case NodeType::BREAK:
        return visitarBreak(
            static_cast<BreakNode *>(node));

    case NodeType::CONTINUE:
        return visitarContinue(
            static_cast<ContinueNode *>(node));

    case NodeType::FUNCTION:
        return visitarFunction(
            static_cast<FunctionNode *>(node));

    case NodeType::FUNCTION_EXPRESSION:
        return visitarFunctionExpression(
            static_cast<FunctionExpressionNode *>(node));

    case NodeType::CALL:
        return visitarCall(
            static_cast<CallNode *>(node));

    case NodeType::IMPORT:
        return visitarImport(
            static_cast<ImportNode *>(node));

    case NodeType::IMPORT_LIST:
        return visitarImportList(static_cast<ImportListNode *>(node));

    case NodeType::SWITCH:
        return visitarSwitch(
            static_cast<SwitchNode *>(node));

    default:
        throw std::runtime_error(
            "Tipo de nó desconhecido.");
    }
}

Value Interpreter::visitarUnary(
    UnaryNode *node)
{

    // ==========================
    // ++
    // ==========================

    if (node->operador == "++")
    {
        if (node->expressao->tipo != NodeType::IDENTIFIER)
        {
            throw std::runtime_error(
                "++ precisa de uma variavel.");
        }

        IdentifierNode *id =
            static_cast<IdentifierNode *>(node->expressao);

        Value valor =
            escopoAtual->obter(id->nome);

        valor.numero++;

        escopoAtual->atribuir(
            id->nome,
            valor);

        return valor;
    }

    // ==========================
    // --
    // ==========================

    if (node->operador == "--")
    {
        if (node->expressao->tipo != NodeType::IDENTIFIER)
        {
            throw std::runtime_error(
                "-- precisa de uma variavel.");
        }

        IdentifierNode *id =
            static_cast<IdentifierNode *>(node->expressao);

        Value valor =
            escopoAtual->obter(id->nome);

        valor.numero--;

        escopoAtual->atribuir(
            id->nome,
            valor);

        return valor;
    }

    // ==========================
    // Restante
    // ==========================

    Value valor =
        visitar(node->expressao);

    if (node->operador == "-")
    {
        return Value::fromNumber(
            -exigirNumero(valor, "-"));
    }

    if (node->operador == "+")
    {
        return valor;
    }

    if (node->operador == "!")
    {
        return Value::fromBoolean(
            !valor.verdadeiro());
    }

    throw std::runtime_error(
        "Operador unario invalido: " +
        node->operador);
}

Value Interpreter::visitarBinary(
    BinaryNode *node)
{

    // =============================
    // ATRIBUIÇÃO
    // =============================

    if (node->operador == "=")
    {

        if (node->esquerda->tipo != NodeType::IDENTIFIER)
        {
            throw std::runtime_error(
                "A esquerda da atribuicao precisa ser uma variavel");
        }

        IdentifierNode *id =
            static_cast<IdentifierNode *>(node->esquerda);

        Value valor =
            visitar(node->direita);

        escopoAtual->atribuir(
            id->nome,
            valor);

        return valor;
    }

    // =============================
    // AVALIA OS DOIS LADOS
    // =============================

    Value esquerda =
        visitar(node->esquerda);

    Value direita =
        visitar(node->direita);

    // =============================
    // SOMA
    // =============================

    if (node->operador == "+")
    {

        if (
            esquerda.tipo == ValueType::STRING ||
            direita.tipo == ValueType::STRING)
        {
            return Value::fromString(
                valorParaTexto(esquerda) +
                valorParaTexto(direita));
        }

        return Value::fromNumber(
            exigirNumero(esquerda, "+") +
            exigirNumero(direita, "+"));
    }
    if (node->operador == "-")
    {
        return Value::fromNumber(
            exigirNumero(esquerda, "-") -
            exigirNumero(direita, "-"));
    }
    if (node->operador == "*")
    {
        return Value::fromNumber(
            exigirNumero(esquerda, "*") *
            exigirNumero(direita, "*"));
    }
    if (node->operador == "/")
    {

        const double divisor = exigirNumero(direita, "/");
        if (divisor == 0)
        {
            throw std::runtime_error(
                "Divisao por zero");
        }

        return Value::fromNumber(
            exigirNumero(esquerda, "/") /
            divisor);
    }
    if (node->operador == "%")
    {
        const double divisor = exigirNumero(direita, "%");
        if (divisor == 0)
        {
            throw std::runtime_error(
                "Divisao por zero");
        }

        return Value::fromNumber(
            fmod(
                exigirNumero(esquerda, "%"),
                divisor));
    }
    if (node->operador == ">")
        return Value::fromBoolean(
            exigirNumero(esquerda, ">") >
            exigirNumero(direita, ">"));

    if (node->operador == "<")
        return Value::fromBoolean(
            exigirNumero(esquerda, "<") <
            exigirNumero(direita, "<"));

    if (node->operador == ">=")
        return Value::fromBoolean(
            exigirNumero(esquerda, ">=") >=
            exigirNumero(direita, ">="));

    if (node->operador == "<=")
        return Value::fromBoolean(
            exigirNumero(esquerda, "<=") <=
            exigirNumero(direita, "<="));
    if (node->operador == "==")
    {

        if (esquerda.tipo != direita.tipo)
            return Value::fromBoolean(false);

        switch (esquerda.tipo)
        {

        case ValueType::NUMBER:
            return Value::fromBoolean(
                esquerda.numero ==
                direita.numero);

        case ValueType::DURATION:
            return Value::fromBoolean(esquerda.duracaoMs == direita.duracaoMs);

        case ValueType::STRING:
            return Value::fromBoolean(
                esquerda.texto ==
                direita.texto);

        case ValueType::BOOLEAN:
            return Value::fromBoolean(
                esquerda.booleano ==
                direita.booleano);

        case ValueType::NULL_VALUE:
            return Value::fromBoolean(true);

        default:
            return Value::fromBoolean(false);
        }
    }
    if (node->operador == "!=")
    {

        if (esquerda.tipo != direita.tipo)
            return Value::fromBoolean(true);

        switch (esquerda.tipo)
        {

        case ValueType::NUMBER:
            return Value::fromBoolean(
                esquerda.numero !=
                direita.numero);

        case ValueType::DURATION:
            return Value::fromBoolean(esquerda.duracaoMs != direita.duracaoMs);

        case ValueType::STRING:
            return Value::fromBoolean(
                esquerda.texto !=
                direita.texto);

        case ValueType::BOOLEAN:
            return Value::fromBoolean(
                esquerda.booleano !=
                direita.booleano);

        case ValueType::NULL_VALUE:
            return Value::fromBoolean(false);

        default:
            return Value::fromBoolean(true);
        }
    }
    if (node->operador == "&&")
    {
        return Value::fromBoolean(
            esquerda.verdadeiro() &&
            direita.verdadeiro());
    }

    if (node->operador == "||")
    {
        return Value::fromBoolean(
            esquerda.verdadeiro() ||
            direita.verdadeiro());
    }

    throw std::runtime_error(
        "Operador invalido: " +
        node->operador);
}
Value Interpreter::visitarNumber(NumberNode *node)
{
    return Value::fromNumber(node->valor);
}
// STRING
Value Interpreter::visitarString(StringNode *node)
{
    return Value::fromString(node->valor);
}
// BOOLEAN
Value Interpreter::visitarBoolean(BooleanNode *node)
{
    return Value::fromBoolean(node->valor);
}
// LISTA
Value Interpreter::visitarList(ListNode *node)
{
    List *lista = new List();

    for (ASTNode *elemento : node->elementos)
    {
        lista->adicionar(
            visitar(elemento));
    }

    return Value::fromLista(lista);
}

Value Interpreter::visitarDuration(DurationNode *node)
{
    const Value quantidade = visitar(node->quantidade);
    if (quantidade.tipo != ValueType::NUMBER)
        throw std::runtime_error("A quantidade da duração precisa ser numérica.");
    return Value::fromDuration(Duration::converterParaMilissegundos(quantidade.numero, node->unidade));
}

void Interpreter::registrarServidor(const std::shared_ptr<HttpServer> &servidor)
{
    if (!servidor)
        return;
    for (const auto &existente : servidoresAtivos)
        if (existente == servidor)
            return;
    servidoresAtivos.push_back(servidor);
}

bool Interpreter::temServidoresAtivos() const
{
    for (const auto &servidor : servidoresAtivos)
        if (servidor && servidor->executando())
            return true;
    return false;
}

void Interpreter::aguardarServidores()
{
    if (!temServidoresAtivos())
        return;

    while (temServidoresAtivos())
    {
        if (HttpServer::paradaSolicitada())
        {
            std::cout << "\n[JLS API] Encerrando servidor HTTP...\n";
            for (const auto &servidor : servidoresAtivos)
                if (servidor)
                    servidor->parar();
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }

    for (const auto &servidor : servidoresAtivos)
        if (servidor)
            servidor->parar();
    servidoresAtivos.clear();
    HttpServer::limparParadaSolicitada();
}

bool Interpreter::temTimersAtivos() const
{
    return tempoRuntime.temTimersAtivos();
}

void Interpreter::aguardarTimers()
{
    tempoRuntime.aguardarTimers();
}

Value Interpreter::visitarObject(ObjectNode *node)
{
    auto *objeto = new Object();
    for (const auto &propriedade : node->propriedades)
        objeto->definir(propriedade.first, visitar(propriedade.second));
    return Value::fromObject(objeto);
}
// INDEX
Value Interpreter::visitarIndex(
    IndexNode *node)
{
    Value objeto =
        visitar(node->objeto);

    Value indice =
        visitar(node->indice);

    if (objeto.tipo != ValueType::LISTA)
    {
        throw std::runtime_error(
            "Somente listas podem ser indexadas.");
    }

    int posicao =
        static_cast<int>(indice.numero);

    posicao--; // JLScript começa em 1

    if (posicao < 0 ||
        static_cast<size_t>(posicao) >= objeto.lista->valores.size())
    {
        throw std::runtime_error(
            "Indice fora da lista.");
    }

    return objeto.lista->valores[posicao];
}
// METHODCALL
Value Interpreter::visitarMethodCall(
    MethodCallNode *node)
{
    Value objeto =
        visitar(node->objeto);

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

        if (node->metodo == "get" || node->metodo == "pegar" ||
            node->metodo == "post" || node->metodo == "postar" ||
            node->metodo == "put" || node->metodo == "atualizar" ||
            node->metodo == "patch" || node->metodo == "modificar" ||
            node->metodo == "delete" || node->metodo == "remover")
        {
            if (node->argumentos.size() != 2)
                throw std::runtime_error("Rota espera caminho e callback.");
            Value rota = visitar(node->argumentos[0]);
            Value callback = visitar(node->argumentos[1]);
            if (rota.tipo != ValueType::STRING || callback.tipo != ValueType::FUNCTION)
                throw std::runtime_error("Rota espera texto e funcao.");

            // O callback e uma funcao JLScript: ao receber uma requisicao,
            // o servidor cria os objetos Request/Response e executa a
            // funcao dentro do interpretador (executarFunctionValue).
            // Nota: o servidor atende conexoes em thread propria; a funcao
            // permanece viva enquanto o escopo do script existir, e o
            // servidor e destruido (e a thread encerrada) junto com ele.
            HttpServer::Handler handler = [this, callback](const Request &pedido, Response &resposta)
            {
                auto *objetoRequest = new RequestObject(pedido);
                auto *objetoResponse = new ResponseObject(resposta);
                std::vector<Value> argumentos;
                argumentos.push_back(Value::fromNative(std::shared_ptr<NativeObject>(objetoRequest)));
                argumentos.push_back(Value::fromNative(std::shared_ptr<NativeObject>(objetoResponse)));
                executarFunctionValue(callback.funcao, argumentos);
            };

            if (node->metodo == "get" || node->metodo == "pegar")
                servidor->get(rota.texto, handler);
            else if (node->metodo == "post" || node->metodo == "postar")
                servidor->post(rota.texto, handler);
            else if (node->metodo == "put" || node->metodo == "atualizar")
                servidor->put(rota.texto, handler);
            else if (node->metodo == "patch" || node->metodo == "modificar")
                servidor->patch(rota.texto, handler);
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

Value Interpreter::visitarNull(NullNode *)
{
    return Value::null();
}

Value Interpreter::visitarIdentifier(IdentifierNode *node)
{
    if (!escopoAtual->existe(node->nome) &&
        (node->nome == "int" || node->nome == "float" || node->nome == "str" || node->nome == "bool"))
        return Value::fromString(node->nome);
    return escopoAtual->obter(node->nome);
}

Value Interpreter::visitarStyleLength(StyleLengthNode *node)
{
    const Value amount = visitar(node->quantidade);
    if (amount.tipo != ValueType::NUMBER || !std::isfinite(amount.numero))
        throw std::runtime_error("StyleUnitError: a medida exige um número finito.");
    static const std::unordered_map<std::string, StyleUnit> units = {
        {"px", StyleUnit::PX}, {"%", StyleUnit::PERCENT}, {"vh", StyleUnit::VH},
        {"vw", StyleUnit::VW}, {"rem", StyleUnit::REM}, {"em", StyleUnit::EM}};
    const auto found = units.find(node->unidade);
    if (found == units.end()) throw std::runtime_error("StyleUnitError: unidade desconhecida '" + node->unidade + "'.");
    return Value::fromStyleLength(amount.numero, found->second);
}

Value Interpreter::visitarUIElement(UIElementNode *node)
{
    std::vector<std::shared_ptr<UIElement>> children;
    for (UIElementNode *child : node->children)
    {
        const Value item = visitarUIElement(child);
        children.push_back(std::static_pointer_cast<UIElement>(item.nativo));
    }
    std::string content;
    if (node->value)
    {
        const Value value = visitar(node->value);
        if (value.tipo != ValueType::STRING)
            throw std::runtime_error("UIElementError: text e button exigem texto.");
        content = value.texto;
    }
    static const std::unordered_set<std::string> textLeafTypes = {
        "button", "h1", "h2", "h3", "h4", "h5", "h6", "p", "span", "label",
        "small", "strong", "b", "em", "i", "u", "mark", "del", "ins", "sub", "sup",
        "blockquote", "pre", "code", "kbd", "samp", "link", "a", "figcaption", "li",
        "dt", "dd", "legend", "output", "summary", "caption", "th", "td", "badge"};
    if (textLeafTypes.count(node->elementType) && content.empty())
    {
        const auto label = std::find_if(children.begin(), children.end(), [](const auto &child) {
            return child && child->elementType == "text";
        });
        if (label != children.end())
        {
            content = (*label)->text;
            children.erase(label);
        }
    }
    static const std::unordered_map<std::string, std::string> aliases = {
        {"classe", "class"}, {"desabilitado", "disabled"}, {"obrigatorio", "required"},
        {"somenteLeitura", "readonly"}, {"selecionado", "selected"}, {"oculto", "hidden"},
        {"multiplo", "multiple"}, {"focoAutomatico", "autofocus"}, {"tipo", "type"},
        {"marcado", "checked"}, {"espacoReservado", "placeholder"}, {"estilo", "style"},
        {"aberto", "open"}, {"valor", "value"}, {"minimo", "min"}, {"maximo", "max"},
        {"rotuloAcessivel", "ariaLabel"}, {"descricaoAcessivel", "ariaDescription"}, {"indiceTab", "tabIndex"}};
    static const std::unordered_set<std::string> booleanAttributes = {
        "disabled", "required", "readonly", "selected", "hidden", "multiple", "autofocus", "checked", "open"};
    const auto attributeAllowed = [&](const std::string &name) {
        const std::string &type = node->elementType;
        if (name == "class" || name == "id" || name == "style" || name == "hidden" || name == "role" ||
            name == "ariaLabel" || name == "ariaDescription" || name == "tabIndex" || name == "title") return true;
        if (name == "disabled") return type == "input" || type == "textarea" || type == "select" || type == "button" || type == "checkbox" || type == "radio" || type == "switch";
        if (name == "required" || name == "readonly") return type == "input" || type == "textarea" || type == "select";
        if (name == "selected") return type == "option";
        if (name == "checked") return type == "checkbox" || type == "radio" || type == "switch";
        if (name == "multiple") return type == "input" || type == "select";
        if (name == "autofocus") return type == "input" || type == "textarea" || type == "select" || type == "button" || type == "checkbox" || type == "radio" || type == "switch";
        if (name == "type") return type == "input" || type == "button";
        if (name == "placeholder") return type == "input" || type == "textarea";
        if (name == "open") return type == "details" || type == "dialog";
        if (name == "href" || name == "target" || name == "rel") return type == "link" || type == "a";
        if (name == "value" || name == "min" || name == "max") return type == "input" || type == "option" || type == "progress" || type == "meter";
        return false;
    };
    std::unordered_map<std::string, Value> attributes;
    for (const auto &attribute : node->attributes)
    {
        const auto alias = aliases.find(attribute.name);
        const std::string name = alias == aliases.end() ? attribute.name : alias->second;
        if (name != "class" && name != "id" && name != "style" && name != "type" && name != "placeholder" &&
            name != "role" && name != "ariaLabel" && name != "ariaDescription" && name != "tabIndex" && name != "title" &&
            name != "href" && name != "target" && name != "rel" && name != "value" && name != "min" && name != "max" &&
            !booleanAttributes.count(name))
            throw std::runtime_error("UIAttributeError: atributo desconhecido '" + attribute.name + "'.");
        if (!attributeAllowed(name))
            throw std::runtime_error("UIAttributeError: o atributo '" + name + "' não é compatível com " + node->elementType + ".");
        const Value value = visitar(attribute.value);
        if (booleanAttributes.count(name) && value.tipo != ValueType::BOOLEAN)
            throw std::runtime_error("UIAttributeError: '" + name + "' exige booleano.");
        if ((name == "class" || name == "id" || name == "type" || name == "placeholder" || name == "role" ||
             name == "ariaLabel" || name == "ariaDescription" || name == "title" || name == "href" || name == "target" || name == "rel") && value.tipo != ValueType::STRING)
            throw std::runtime_error("UIAttributeError: '" + name + "' exige texto.");
        if ((name == "tabIndex" || name == "value" || name == "min" || name == "max") && value.tipo != ValueType::NUMBER && value.tipo != ValueType::STRING)
            throw std::runtime_error("UIAttributeError: '" + name + "' exige número ou texto.");
        if (name == "style" &&
            (value.tipo != ValueType::NATIVE_OBJECT ||
             !std::dynamic_pointer_cast<StyleObject>(value.nativo)))
            throw std::runtime_error("UIAttributeError: 'style/estilo' exige um objeto criado por style({...}).");
        attributes[name] = value;
    }
    const auto onlyChildren = [&](std::initializer_list<const char *> allowed) {
        for (const auto &child : children)
        {
            bool valid = false;
            for (const char *type : allowed) if (child->elementType == type) { valid = true; break; }
            if (!valid) throw std::runtime_error("UIElementError: '" + child->elementType + "' não pode ser filho de " + node->elementType + ".");
        }
    };
    if (node->elementType == "table") onlyChildren({"caption", "colgroup", "thead", "tbody", "tfoot", "tr"});
    else if (node->elementType == "thead" || node->elementType == "tbody" || node->elementType == "tfoot") onlyChildren({"tr"});
    else if (node->elementType == "tr") onlyChildren({"th", "td"});
    else if (node->elementType == "ul" || node->elementType == "ol") onlyChildren({"li"});
    else if (node->elementType == "select") onlyChildren({"option", "optgroup"});
    else if (node->elementType == "optgroup") onlyChildren({"option"});
    if ((node->elementType == "input" || node->elementType == "textarea" || node->elementType == "checkbox" || node->elementType == "radio" ||
         node->elementType == "switch" || node->elementType == "br" || node->elementType == "hr" || node->elementType == "separator" ||
         node->elementType == "progress" || node->elementType == "meter") && !children.empty())
        throw std::runtime_error("UIElementError: '" + node->elementType + "' não aceita elementos filhos.");
    return Value::fromNative(std::make_shared<UIElement>(node->elementType, std::move(content), std::move(attributes), std::move(children)));
}

Value Interpreter::visitarVariable(VariableNode *node)
{
    Value valor = visitar(node->valor);

    //============================
    // Validação do tipo lista
    //============================
    if (node->palavra == "lista")
    {
        if (valor.tipo != ValueType::LISTA)
        {
            throw std::runtime_error(
                "Uma variável do tipo 'lista' deve receber uma lista [1,2,3,4,5].");
        }
    }

    escopoAtual->definir(
        node->nome,
        valor);

    return valor;
}

Value Interpreter::visitarFunction(FunctionNode *node)
{
    // As formas `nome() {}` e `func nome() {}` chegam ao mesmo FunctionNode.
    // Mantemos o índice histórico de declarações para compatibilidade e também
    // expomos a função como Value, permitindo armazenar, passar e retornar a
    // mesma representação usada por funções anônimas.
    escopoAtual->definirFuncao(
        node->nome,
        node);

    if (escopoAtual == &global)
    {
        escopoAtual->definir(node->nome, Value::fromFunction(new Function(
                                             node->nome, node->parametros, node->corpo, &global,
                                             node->valoresPadrao)));
    }
    else
    {
        escopoAtual->definir(node->nome, Value::fromFunction(new Function(
                                             node->nome, node->parametros, node->corpo,
                                             Scope::capturar(escopoAtual, &global), node->valoresPadrao)));
    }

    return Value::null();
}

Value Interpreter::visitarImport(
    ImportNode *node)
{
    const bool hasJlsExtension = node->pacote.size() >= 4 &&
        node->pacote.compare(node->pacote.size() - 4, 4, ".jls") == 0;
    const bool sourceImport = !node->pacote.empty() &&
        (hasJlsExtension || node->pacote.front() == '.' ||
         node->pacote.find('/') != std::string::npos || node->pacote.find('\\') != std::string::npos);
    if (sourceImport) return importarFonte(node);

    moduleResolver.carregar(node->pacote);
    Value valor = Value::null();

    if (node->pacote == "#math")
        valor = Value::fromModule(MathModule::criar());
    else if (node->pacote == "#api")
        valor = Value::fromModule(ApiModule::criar());
    else if (node->pacote == "#json")
        valor = Value::fromModule(JsonModule::criar());
    else if (node->pacote == "#system")
        valor = escopoAtual->existe("system")
                    ? escopoAtual->obter("system")
                    : Value::fromModule(SystemModule::criar());
    else if (node->pacote == "#whatsapp")
        valor = Value::fromModule(WhatsAppModule::criar());
    else if (node->pacote == "#watch")
        valor = Value::fromModule(WatchModule::criar());
    else if (node->pacote == "#connector")
        valor = Value::fromModule(ConnectorModule::criar());
    else if (node->pacote == "#mobile")
        valor = Value::fromModule(MobileModule::criar());
    else if (node->pacote == "#file")
        valor = Value::fromModule(FileModule::criar());
    else if (node->pacote == "#env")
        valor = Value::fromModule(EnvModule::criar());
    else if (node->pacote == "#log")
        valor = Value::fromModule(LogModule::criar());
    else if (node->pacote == "#csv")
        valor = Value::fromModule(CsvModule::criar());
    else if (node->pacote == "#database")
        valor = Value::fromModule(DatabaseModule::criar());
    else if (node->pacote == "#crypto")
        valor = Value::fromModule(CryptoModule::criar());
    else if (node->pacote == "#compress")
        valor = Value::fromModule(CompressModule::criar());
    else if (node->pacote == "#xml")
        valor = Value::fromModule(XmlModule::criar());
    else if (node->pacote == "#process")
        valor = Value::fromModule(ProcessModule::criar());
    else if (node->pacote == "#net")
        valor = Value::fromModule(NetModule::criar([this](Function *callback) {
            const std::shared_ptr<Function> persistente = callback->capturarClosure(&global);
            return [this, persistente](const std::vector<Value> &argumentos) {
                return executarFunctionValue(persistente.get(), argumentos);
            };
        }));
    else if (node->pacote == "#thread")
        valor = Value::fromModule(ThreadModule::criar([this](Function *callback) {
            return criarCallbackIsolado(callback);
        }));
    else if (node->pacote == "#test")
        valor = Value::fromModule(TestModule::criar([this](Function *callback) {
            const std::shared_ptr<Function> persistente = callback->capturarClosure(&global);
            return [this, persistente](const std::vector<Value> &argumentos) {
                return executarFunctionValue(persistente.get(), argumentos);
            };
        }));
    else if (node->pacote == "#cli")
        valor = Value::fromModule(CliModule::criar([this](Function *callback) {
            const std::shared_ptr<Function> persistente = callback->capturarClosure(&global);
            return [this, persistente](const std::vector<Value> &argumentos) {
                return executarFunctionValue(persistente.get(), argumentos);
            };
        }));
    else if (node->pacote == "#email")
        valor = Value::fromModule(EmailModule::criar());
    else if (node->pacote == "#image")
        valor = Value::fromModule(ImageModule::criar());
    else if (node->pacote == "#audio")
        valor = Value::fromModule(AudioModule::criar());
    else if (node->pacote == "#style")
        valor = Value::fromModule(StyleModule::criar());
    else if (node->pacote == "#ui")
        valor = Value::fromModule(UIModule::criar());
    else if (node->pacote == "#compiler" || node->pacote == "#compilador")
        valor = Value::fromModule(CompilerModule::criar());

    if (valor.tipo == ValueType::NULL_VALUE)
        return valor;

    std::string nomeLocal = node->apelido.empty() ? node->pacote.substr(1) : node->apelido;
    if (escopoAtual->existe(nomeLocal) && !(node->apelido.empty() && nomeLocal == "system"))
        throw std::runtime_error("O nome importado '" + nomeLocal + "' já está em uso.");
    escopoAtual->definir(nomeLocal, valor);
    return valor;
}

Value Interpreter::visitarImportList(ImportListNode *node)
{
    Value resultado = Value::null();
    for (ImportNode *item : node->imports)
        resultado = visitarImport(item);
    return resultado;
}

Value Interpreter::visitarMember(MemberNode *node)
{
    const Value objeto = visitar(node->objeto);
    if (objeto.tipo == ValueType::MODULE && objeto.modulo)
        return objeto.modulo->obter(node->nome);
    if (objeto.tipo == ValueType::OBJECT && objeto.objeto)
        return objeto.objeto->obter(node->nome);
    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->possuiPropriedade(node->nome))
        return objeto.nativo->obterPropriedade(node->nome);
    throw std::runtime_error("Propriedade '" + node->nome + "' nao existe.");
}

CallArguments Interpreter::avaliarArgumentos(
    const std::vector<ASTNode *> &posicionais,
    const std::vector<NamedArgumentNode *> &nomeados)
{
    CallArguments resultado;
    for (ASTNode *argumento : posicionais)
        resultado.positional.push_back(visitar(argumento));
    for (NamedArgumentNode *argumento : nomeados)
        resultado.named.emplace(argumento->nome, visitar(argumento->valor));
    return resultado;
}

Value Interpreter::importarFonte(ImportNode *node)
{
    namespace fs = std::filesystem;
    if (!node->apelido.empty())
        throw std::runtime_error("Import de arquivo .jls compartilha o escopo atual e nao aceita alias.");

    fs::path path = fs::u8path(node->pacote);
    if (path.is_relative())
        path = (sourceStack.empty() ? fs::current_path() : sourceStack.back().parent_path()) / path;

    std::error_code error;
    path = fs::weakly_canonical(fs::absolute(path, error), error);
    if (error || !fs::is_regular_file(path))
        throw std::runtime_error("Arquivo importado nao encontrado: " + node->pacote);
    if (path.extension() != ".jls")
        throw std::runtime_error("Import de fonte exige um arquivo .jls: " + path.u8string());

    const std::string key = path.u8string();
    if (std::find(sourceStack.begin(), sourceStack.end(), path) != sourceStack.end())
        throw std::runtime_error("Import circular detectado em: " + key);
    if (importedSources.find(key) != importedSources.end()) return Value::null();

    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Nao foi possivel ler o arquivo importado: " + key);
    const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    try
    {
        Lexer lexer(source);
        Parser parser(lexer.analisar());
        std::vector<ASTNode*> tree = parser.analisar();
        adotarNos(parser.liberarNos());
        Value result = executar(tree, key);
        importedSources.insert(key);
        return result;
    }
    catch (const std::exception& exception)
    {
        throw std::runtime_error("Falha no import '" + key + "': " + exception.what());
    }
}

Value Interpreter::executarFunctionValue(Function *funcao, const std::vector<Value> &argumentos)
{
    return executarFunctionValue(funcao, CallArguments{argumentos, {}});
}

std::function<Value(const std::vector<Value>&)> Interpreter::criarCallbackIsolado(Function *funcao)
{
    if (!funcao) throw std::runtime_error("Callback isolado inválido.");
    const std::string nome = funcao->getNome();
    const std::vector<std::string> parametros = funcao->getParametros();
    const std::vector<ASTNode *> padroes = funcao->getValoresPadrao();
    ASTNode *corpo = funcao->getCorpo();
    return [nome, parametros, padroes, corpo](const std::vector<Value> &argumentos) {
        Interpreter isolado;
        Function callback(nome, parametros, corpo, &isolado.global, padroes);
        return isolado.executarFunctionValue(&callback, argumentos);
    };
}

Value Interpreter::executarFunctionValue(Function *funcao, const CallArguments &argumentos)
{
    Scope novoEscopo(funcao->getClosure());
    Scope *anterior = escopoAtual;
    escopoAtual = &novoEscopo;
    const auto &parametros = funcao->getParametros();
    const auto &padroes = funcao->getValoresPadrao();

    Value resultado;
    try
    {
        if (argumentos.positional.size() > parametros.size())
            throw std::runtime_error("ArgumentError: a função '" + funcao->getNome() +
                                     "' recebeu argumentos posicionais demais.");

        std::vector<bool> informado(parametros.size(), false);
        std::vector<Value> valores(parametros.size());
        for (size_t i = 0; i < argumentos.positional.size(); ++i)
        {
            valores[i] = argumentos.positional[i];
            informado[i] = true;
        }
        for (const auto &nomeado : argumentos.named)
        {
            const auto encontrado = std::find(parametros.begin(), parametros.end(), nomeado.first);
            if (encontrado == parametros.end())
                throw std::runtime_error("ArgumentError: o argumento '" + nomeado.first +
                                         "' não existe em '" + funcao->getNome() + "'.");
            const size_t indice = static_cast<size_t>(std::distance(parametros.begin(), encontrado));
            if (informado[indice])
                throw std::runtime_error("ArgumentError: o argumento '" + nomeado.first +
                                         "' foi informado como posicional e também por nome.");
            valores[indice] = nomeado.second;
            informado[indice] = true;
        }
        for (size_t i = 0; i < parametros.size(); ++i)
        {
            if (!informado[i])
            {
                if (i >= padroes.size() || !padroes[i])
                    throw std::runtime_error("ArgumentError: o argumento obrigatório '" + parametros[i] +
                                             "' não foi informado em '" + funcao->getNome() + "'.");
                valores[i] = visitar(padroes[i]);
            }
            escopoAtual->definir(parametros[i], valores[i]);
        }
        visitar(funcao->getCorpo());
        resultado = Value::semRetorno();
    }
    catch (ReturnException &retorno)
    {
        resultado = retorno.valor;
    }
    catch (const std::exception &error)
    {
        escopoAtual = anterior;
        throw std::runtime_error(std::string(error.what()) + "\n  em " + funcao->getNome() + "()");
    }
    catch (...)
    {
        escopoAtual = anterior;
        throw;
    }

    escopoAtual = anterior;
    return resultado;
}

Value Interpreter::visitarFunctionExpression(FunctionExpressionNode *node)
{
    if (escopoAtual == &global)
        return Value::fromFunction(new Function(
            "<anonima>", node->parametros, node->corpo, &global, node->valoresPadrao));

    // Captura todo o ambiente léxico no momento da criação. O shared_ptr fica
    // pertencendo ao Function e sobrevive ao retorno do escopo da pilha.
    return Value::fromFunction(new Function(
        "<anonima>", node->parametros, node->corpo,
        Scope::capturar(escopoAtual, &global), node->valoresPadrao));
}

std::string Interpreter::valorParaTexto(Value valor)
{
    return valor.toString();
}

Value Interpreter::visitarBlock(
    BlockNode *node)
{

    Value resultado =
        Value::null();

    for (ASTNode *comando : node->comandos)
    {
        resultado =
            visitar(comando);
    }

    return resultado;
}

Value Interpreter::visitarIf(
    IfNode *node)
{

    Value condicao =
        visitar(node->condicao);

    if (condicao.verdadeiro())
    {

        if (node->verdadeiro != nullptr)
        {
            return visitar(
                node->verdadeiro);
        }
    }
    else
    {

        if (node->falso != nullptr)
        {
            return visitar(
                node->falso);
        }
    }

    return Value::null();
}

Value Interpreter::visitarWhile(
    WhileNode *node)
{

    while (!TimeRuntime::paradaFoiSolicitada() &&
        visitar(node->condicao).verdadeiro())
    {
        try
        {
            visitar(node->corpo);
        }
        catch (BreakException &)
        {
            break;
        }
        catch (ContinueException &)
        {
            // Volta para a condicao (reavaliada no topo do while).
        }
    }

    return Value::null();
}

Value Interpreter::visitarFor(
    ForNode *node)
{

    if (node->inicializador)
    {
        visitar(node->inicializador);
    }

    while (!TimeRuntime::paradaFoiSolicitada() &&
        (!node->condicao || visitar(node->condicao).verdadeiro()))
    {

        try
        {
            visitar(node->corpo);
        }
        catch (BreakException &)
        {
            break;
        }
        catch (ContinueException &)
        {
            // Pula o restante do corpo e segue para o incremento.
        }

        if (node->incremento)
        {
            visitar(node->incremento);
        }
    }

    return Value::null();
}

Value Interpreter::visitarSwitch(SwitchNode *node)
{
    Value valorSwitch = visitar(node->expressao);

    for (CaseNode *caso : node->casos)
    {
        // default
        if (caso->padrao)
        {
            return visitar(caso->corpo);
        }

        // compara todos os valores do case
        for (ASTNode *expr : caso->valores)
        {
            Value valorCase = visitar(expr);

            if (compararValores(valorSwitch, valorCase))
            {
                return visitar(caso->corpo);
            }
        }
    }

    return Value::null();
}

Value Interpreter::visitarReturn(
    ReturnNode *node)
{

    if (node->valor == nullptr)
    {
        throw ReturnException(
            Value::null());
    }

    throw ReturnException(
        visitar(
            node->valor));
}
// VISITACALL

Value Interpreter::visitarCall(CallNode *node)
{
    CallArguments argumentos = avaliarArgumentos(node->argumentos, node->argumentosNomeados);

    if (node->nome == "rgb" || node->nome == "rgba")
    {
        const size_t expected = node->nome == "rgb" ? 3 : 4;
        if (argumentos.hasNamed() || argumentos.positional.size() != expected)
            throw std::runtime_error("StyleColorError: " + node->nome + "() exige " + std::to_string(expected) + " números.");
        int channels[4] = {0, 0, 0, 255};
        for (size_t i = 0; i < 3; ++i)
        {
            const Value &part = argumentos.positional[i];
            if (part.tipo != ValueType::NUMBER || part.numero < 0 || part.numero > 255 || part.numero != std::floor(part.numero))
                throw std::runtime_error("StyleColorError: canais RGB devem ser inteiros entre 0 e 255.");
            channels[i] = static_cast<int>(part.numero);
        }
        if (expected == 4)
        {
            const Value &alpha = argumentos.positional[3];
            if (alpha.tipo != ValueType::NUMBER || alpha.numero < 0 || alpha.numero > 1)
                throw std::runtime_error("StyleColorError: alpha deve estar entre 0 e 1.");
            channels[3] = static_cast<int>(std::lround(alpha.numero * 255));
        }
        const char *digits = "0123456789abcdef";
        std::string result = "#";
        for (size_t i = 0; i < expected; ++i)
        {
            result += digits[(channels[i] >> 4) & 15];
            result += digits[channels[i] & 15];
        }
        return Value::fromString(result);
    }

    if (node->nome == "esperar" || node->nome == "wait")
    {
        if (argumentos.hasNamed() || argumentos.positional.size() != 1)
            throw std::runtime_error(node->nome + "() espera exatamente uma duração.");
        tempoRuntime.esperar(TimeRuntime::extrairDuracao(argumentos.positional[0], node->nome + "()"));
        return Value::null();
    }

    // Função nativa
    if (Builtin::existe(node->nome))
    {
        return Builtin::executar(
            node->nome,
            argumentos);
    }

    // Funções são valores de primeira classe: `va f = func() {}; f();`.
    // Uma variável existente que não contém função recebe um erro específico,
    // em vez de cair no diagnóstico genérico de função inexistente.
    if (escopoAtual->existe(node->nome))
    {
        Value chamada = escopoAtual->obter(node->nome);
        if (chamada.tipo == ValueType::MODULE && chamada.modulo && chamada.modulo->existeNativo("__call"))
            return chamada.modulo->executarNativo("__call", argumentos);
        if (chamada.tipo != ValueType::FUNCTION || !chamada.funcao)
            throw std::runtime_error("O valor '" + node->nome + "' não pode ser chamado porque não é uma função.");
        return executarFunctionValue(chamada.funcao, argumentos);
    }

    // Função do usuário
    if (escopoAtual->existeFuncao(node->nome))
    {
        FunctionNode *func =
            escopoAtual->obterFuncao(node->nome);

        Function temporaria(func->nome, func->parametros, func->corpo, escopoAtual, func->valoresPadrao);
        return executarFunctionValue(&temporaria, argumentos);
    }

    throw std::runtime_error(
        "Funcao nao encontrada: " +
        node->nome);
}

Value Interpreter::visitarBreak(BreakNode *)
{
    throw BreakException();
}

Value Interpreter::visitarContinue(ContinueNode *)
{
    throw ContinueException();
}

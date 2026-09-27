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
#include "../std/sql/sql_module.hpp"
#include "../std/system/system_module.hpp"
#include "../std/jlai/jlai_module.hpp"
#include "../std/whatsapp/whatsapp_module.hpp"
#include "../std/watch/watch_module.hpp"
#include "../std/api/api_module.hpp"
#include "../std/json/json_module.hpp"
#include "../std/time/duration.hpp"
#include "../std/time/time_module.hpp"
#include "../std/connector/connector_module.hpp"
#include "../std/mobile/mobile_module.hpp"
#include "../package/manifest.hpp"

#include <cmath>
#include <stdexcept>
#include <iostream>
#include <vector>
#include <string>
#include <set>
#include <cctype>
#include <filesystem>
#include <chrono>
#include <thread>
#include <algorithm>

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

    // API nativa global: system e sistema são o mesmo objeto.
    Module *sistema = SystemModule::criar();
    global.definir("system", Value::fromModule(sistema));
    global.definir("sistema", Value::fromModule(sistema));

    Module *tempo = TimeModule::criar(tempoRuntime, [this](Function *callback)
                                      {
        const std::shared_ptr<Function> persistente = callback->capturarClosure(&global);
        return [this, persistente] { executarFunctionValue(persistente.get(), std::vector<Value>{}); }; });
    global.definir("tempo", Value::fromModule(tempo));
    global.definir("time", Value::fromModule(tempo));
}
void Interpreter::executar(
    std::vector<ASTNode *> arvore)
{
    TimeRuntime::limparParadaSolicitada();
    for (ASTNode *node : arvore)
    {
        visitar(node);
    }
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

    case NodeType::ALIAS_LIST:
        return visitarAliases(static_cast<AliasListNode *>(node));

    case NodeType::INFO:
        return visitarInfo(static_cast<InfoNode *>(node));

    case NodeType::LIBRARY:
    case NodeType::API_LIBRARY:
        return visitarLibrary(static_cast<LibraryNode *>(node));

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
        posicao >= objeto.lista->valores.size())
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

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->tipo() == "sql_database")
    {
        auto handle = std::dynamic_pointer_cast<NativeHandle<SqlDatabase>>(objeto.nativo);
        if (!handle)
            throw std::runtime_error("Conexao SQL invalida.");
        const auto banco = handle->obter();
        if (node->metodo == "desconectar")
        {
            banco->desconectar();
            return Value::null();
        }
        if (node->metodo == "reconectar")
        {
            banco->reconectar();
            return Value::null();
        }
        if (node->metodo == "status")
        {
            auto *resultado = new Object();
            resultado->definir("tipo", Value::fromString(banco->tipo()));
            resultado->definir("conectado", Value::fromBoolean(banco->conectado()));
            resultado->definir("driver", Value::fromString("pendente"));
            return Value::fromObject(resultado);
        }
        if (node->metodo == "tabela")
        {
            if (node->argumentos.size() != 1)
                throw std::runtime_error("db.tabela espera o nome da tabela.");
            Value nome = visitar(node->argumentos[0]);
            if (nome.tipo != ValueType::STRING)
                throw std::runtime_error("O nome da tabela precisa ser texto.");
            return Value::fromNative(std::make_shared<NativeHandle<SqlTable>>("sql_table", std::make_shared<SqlTable>(banco, nome.texto)));
        }
        if (node->metodo == "query")
        {
            if (node->argumentos.size() != 1)
                throw std::runtime_error("db.query espera SQL.");
            return Value::fromString(banco->sql(visitar(node->argumentos[0]).toString()));
        }
        throw std::runtime_error("Metodo SQL ainda nao possui gerador: " + node->metodo);
    }

    if (objeto.tipo == ValueType::NATIVE_OBJECT && objeto.nativo && objeto.nativo->tipo() == "sql_table")
    {
        auto handle = std::dynamic_pointer_cast<NativeHandle<SqlTable>>(objeto.nativo);
        if (!handle)
            throw std::runtime_error("Tabela SQL invalida.");
        std::vector<Value> argumentos;
        for (ASTNode *argumento : node->argumentos)
            argumentos.push_back(visitar(argumento));
        return handle->obter()->executar(node->metodo, argumentos);
    }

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
        if ((node->metodo == "header" || node->metodo == "cabecalho") && node->argumentos.size() == 1)
            return Value::fromString(requisicao->obter().header(visitar(node->argumentos[0]).toString()));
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
    return escopoAtual->obter(node->nome);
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
    if (!node->pacote.empty() && node->pacote.front() == '#')
    {
        std::string alias = node->pacote.substr(1);
        if (!alias.empty())
            alias[0] = static_cast<char>(std::tolower(alias[0]));
        if (escopoAtual->existe(alias))
            return escopoAtual->obter(alias);
    }
    moduleResolver.carregar(node->pacote);

    if (node->pacote == "#math")
    {
        auto *modulo = MathModule::criar();
        escopoAtual->definir("math", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    // "matematica" e declarado modulo oficial pelo ModuleResolver
    // (modulosNativos) e segue o padrao de nomes em portugues da
    // linguagem (system/sistema). Registra o mesmo modulo de math.
    if (node->pacote == "#matematica")
    {
        auto *modulo = MathModule::criar();
        escopoAtual->definir("matematica", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#api")
    {
        auto *modulo = ApiModule::criar();
        escopoAtual->definir("api", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#json")
    {
        auto *modulo = JsonModule::criar();
        escopoAtual->definir("json", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#sistema" || node->pacote == "#system")
    {
        // system/sistema ja sao globais desde o inicio da execucao.
        if (escopoAtual->existe("sistema"))
            return escopoAtual->obter("sistema");
        auto *modulo = SystemModule::criar();
        escopoAtual->definir("system", Value::fromModule(modulo));
        escopoAtual->definir("sistema", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#sql")
    {
        auto *modulo = SqlModule::criar();
        escopoAtual->definir("sql", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#jlai")
    {
        auto *modulo = JlaiModule::criar();
        escopoAtual->definir("jlai", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#whatsapp")
    {
        auto *modulo = WhatsAppModule::criar();
        escopoAtual->definir("whatsapp", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#watch")
    {
        auto *modulo = WatchModule::criar();
        escopoAtual->definir("watch", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#conector" || node->pacote == "#connector")
    {
        if (escopoAtual->existe("conector"))
            return escopoAtual->obter("conector");
        auto *modulo = ConnectorModule::criar();
        escopoAtual->definir("conector", Value::fromModule(modulo));
        escopoAtual->definir("connector", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    if (node->pacote == "#mobile")
    {
        if (escopoAtual->existe("mobile"))
            return escopoAtual->obter("mobile");
        auto *modulo = MobileModule::criar();
        escopoAtual->definir("mobile", Value::fromModule(modulo));
        return Value::fromModule(modulo);
    }

    return Value::null();
}

Value Interpreter::visitarImportList(ImportListNode *node)
{
    Value resultado = Value::null();
    for (ImportNode *item : node->imports)
        resultado = visitarImport(item);
    return resultado;
}

Value Interpreter::visitarAliases(AliasListNode *node)
{
    for (const auto &[pacote, apelido] : node->apelidos)
    {
        std::string nomePadrao = pacote;
        if (!nomePadrao.empty() && nomePadrao.front() == '#')
            nomePadrao.erase(0, 1);
        if (!nomePadrao.empty())
            nomePadrao[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(nomePadrao[0])));

        if (!escopoAtual->existe(nomePadrao))
            throw std::runtime_error("Nao e possivel criar o apelido '" + apelido + "': a biblioteca '" + pacote + "' nao foi importada.");
        if (escopoAtual->existe(apelido))
            throw std::runtime_error("Apelido ja esta em uso: " + apelido);
        escopoAtual->definir(apelido, escopoAtual->obter(nomePadrao));
    }
    return Value::null();
}

Value Interpreter::visitarMember(MemberNode *node)
{
    const Value objeto = visitar(node->objeto);
    if (objeto.tipo == ValueType::MODULE && objeto.modulo)
        return objeto.modulo->obter(node->nome);
    if (objeto.tipo == ValueType::OBJECT && objeto.objeto)
        return objeto.objeto->obter(node->nome);
    throw std::runtime_error("Propriedade '" + node->nome + "' nao existe.");
}

Value Interpreter::visitarInfo(InfoNode *node)
{
    metadadosAtuais.clear();
    for (const auto &propriedade : node->propriedades)
        metadadosAtuais[propriedade.first] = visitar(propriedade.second).toString();
    return Value::null();
}

Value Interpreter::visitarLibrary(LibraryNode *node)
{
    auto *modulo = new Module(node->nome);
    for (FunctionNode *declaracao : node->funcoes)
    {
        modulo->definir(
            declaracao->nome,
            Value::fromFunction(new Function(declaracao->nome, declaracao->parametros,
                                             declaracao->corpo, escopoAtual,
                                             declaracao->valoresPadrao)),
            declaracao->privado);
    }

    // Bibliotecas usam nome minusculo como convencao de acesso: Math -> math.
    std::string alias = node->nome;
    if (!alias.empty())
        alias[0] = static_cast<char>(std::tolower(alias[0]));
    escopoAtual->definir(alias, Value::fromModule(modulo));
    const std::string nomeManifesto = metadadosAtuais.count("nome") ? metadadosAtuais.at("nome") : node->nome;
    PackageManifest::salvar(std::filesystem::current_path() / nomeManifesto,
                            nomeManifesto, node->api ? "api" : "biblioteca", "", metadadosAtuais);
    return Value::fromModule(modulo);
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

Value Interpreter::executarFunctionValue(Function *funcao, const std::vector<Value> &argumentos)
{
    return executarFunctionValue(funcao, CallArguments{argumentos, {}});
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

    while (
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

    while (
        !node->condicao ||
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

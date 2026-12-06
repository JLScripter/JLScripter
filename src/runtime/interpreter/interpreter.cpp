#include "runtime/modules/library_manifest.hpp"
#include "runtime/interpreter/interpreter.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "std/test/test_module.hpp"
#include "runtime/modules/official_modules.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include "runtime/math/native_math.hpp"
#include "runtime/http/native_api.hpp"
#include "runtime/core/error_value.hpp"
#include "network/http/server/http_server.hpp"
#include "runtime/time/time_selector.hpp"
#include <chrono>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <thread>

Interpreter::Interpreter(bool restricted) : restrictedExecution(restricted), moduleResolver(moduleRegistry)
{
    escopoAtual = &global;

    Builtin::iniciar();
    global.definir("PI", NativeMath::modulo().obter("PI"));
    global.definir("E", NativeMath::modulo().obter("E"));
    asyncContext=std::make_shared<AsyncContext>();
    asyncContext->callbackFactory=[this](Function *callback){auto retained=callback->capturarClosure(&global);return [this,retained](const std::vector<Value>&args){return executarFunctionValue(retained.get(),args);};};
    asyncContext->tick=[this]{tempoRuntime.esperar(0);};

    // `system` permanece disponível globalmente por compatibilidade com o
    // runtime; o alias duplicado `sistema` foi removido.
    registrarModulosOficiais(moduleRegistry, tempoRuntime, [this](Function *callback)
                             {
            const auto retained = callback->capturarClosure(&global);
            return [this, retained](const std::vector<Value>& args) { return executarFunctionValue(retained.get(), args); }; }, [this](Function *callback)
                             { return criarCallbackIsolado(callback); }, [this](Function *callback)
                             {
            const auto retained = callback->capturarClosure(&global);
            return [this, retained] { executarFunctionValue(retained.get(), std::vector<Value>{}); }; }, asyncContext,
            [this, alive=std::weak_ptr<bool>(lifetime)] {
                return !alive.expired() && escopoAtual->containsModule(moduleRegistry.resolver("audio"));
            });
    if (!restrictedExecution)
    {
        auto *apiModule=moduleRegistry.resolver("api");
        NativeApi::registrar(*apiModule,asyncContext);
        global.definir("api",Value::fromModule(apiModule));
        global.definir("system", Value::fromModule(moduleRegistry.resolver("system")));
        Module* arquivos=moduleRegistry.resolver("arquivo");
        global.definir("arquivo",Value::fromModule(arquivos));
        global.definir("file",Value::fromModule(arquivos));
    }
    Module *tempo = moduleRegistry.resolver("time");
    global.definir("tempo", Value::fromModule(tempo));
    global.definir("time", Value::fromModule(tempo));
    for (const auto &selector : jls::time::selectors)
        global.definir(selector.name, Value::fromNative(std::make_shared<jls::time::TimeSelector>(selector.field)));
}

Interpreter::~Interpreter()
{
    lifetime.reset();
    // Stop callbacks before clearing their lexical environments. The AST is
    // declared first and remains alive until after all scope/native teardown.
    for (const auto &server : servidoresAtivos)
        if (server)
            server->parar();
    servidoresAtivos.clear();
    asyncContext->shutdown();
    tempoRuntime.cancelarTodos();
    global.encerrar();
}

void Interpreter::adotarNos(std::vector<std::unique_ptr<ASTNode>> nodes)
{
    if (sessionNodeLimit && nodes.size() > sessionNodeLimit - std::min(sessionNodeLimit, astNodes.size()))
        throw std::runtime_error("Limite de AST da sessao atingido (incluindo imports). Use .reset.");
    astNodes.reserve(astNodes.size() + nodes.size());
    for (auto &node : nodes)
        astNodes.push_back(std::move(node));
}
Value Interpreter::executar(std::vector<ASTNode *> arvore, const std::string &sourceName)
{
    const auto previousTestSource=TestModule::origem(sourceName.empty()?"<terminal>":sourceName);
    struct TestSourceGuard {std::string previous;~TestSourceGuard(){TestModule::origem(std::move(previous));}} testSourceGuard{previousTestSource};
    TimeRuntime::limparParadaSolicitada();
    bool pushedSource = false;
    if (!sourceName.empty() && sourceName.front() != '<')
    {
        std::error_code error;
        std::filesystem::path sourcePath = std::filesystem::absolute(std::filesystem::u8path(sourceName), error);
        if (!error)
            sourcePath = std::filesystem::weakly_canonical(sourcePath, error);
        if (!error)
        {
            sourceStack.push_back(sourcePath);
            pushedSource = true;
        }
    }
    Scope *caller = escopoAtual;
    std::unique_ptr<Scope> fileScope;
    Value ultimo = Value::null();
    try
    {
        if (pushedSource && !restrictedExecution && sourceStack.back().extension() == ".jls"
            && std::filesystem::is_regular_file(sourceStack.back())) {
            const auto bindings = jls::libraries::bindingsFor(sourceStack.back(), arvore);
            if (!bindings.empty() || caller->hasFileOverlay()) {
                std::vector<std::pair<std::string, Value>> aliases;
                for (const auto &binding : bindings)
                    aliases.emplace_back(binding.alias, Value::fromModule(moduleResolver.carregar("#" + binding.module)));
                fileScope = std::make_unique<Scope>(caller, aliases);
                escopoAtual = fileScope.get();
            }
        }
        for (ASTNode *node : arvore)
        {
            if (TimeRuntime::paradaFoiSolicitada())
                break;
            ultimo = visitar(node);
        }
    }
    catch (...)
    {
        escopoAtual = caller;
        if (pushedSource)
            sourceStack.pop_back();
        throw;
    }
    escopoAtual = caller;
    if (pushedSource)
        sourceStack.pop_back();
    return ultimo;
}
Value Interpreter::visitar(ASTNode *node)
{
    jls::cancellation::check();

    switch (node->tipo)
    {
    case NodeType::PIPELINE: return visitarPipeline(static_cast<PipelineNode *>(node));
    case NodeType::EXTRACT: return visitarExtract(static_cast<ExtractNode *>(node));
    case NodeType::AWAIT:
    {
        if(!awaitAllowed)throw ValueError(errorValue("AsyncContextError","aguarda/await exige uma funcao fluxo/async."));
        auto value=visitar(static_cast<AwaitNode*>(node)->value);
        auto future=value.tipo==ValueType::NATIVE_OBJECT?std::dynamic_pointer_cast<AsyncValue>(value.nativo):nullptr;
        if(!future)throw ValueError(errorValue("AsyncTypeError","aguarda/await exige ApiRequest ou valor assincrono."));
        return asyncContext->await(future);
    }
    case NodeType::THROW:
        throw ValueError(visitar(static_cast<ThrowNode*>(node)->value));

    case NodeType::NUMBER:
        return visitarNumber(
            static_cast<NumberNode *>(node));

    case NodeType::DURATION:
        return visitarDuration(static_cast<DurationNode *>(node));
    case NodeType::STYLE_LENGTH:
        return visitarStyleLength(static_cast<StyleLengthNode *>(node));

    case NodeType::COLOR:
        return visitarColor(static_cast<ColorNode *>(node));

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
    case NodeType::STYLE_SHEET:
        return visitarStyleSheet(static_cast<StyleSheetNode *>(node));
    case NodeType::STYLE_BLOCK:
        return visitarStyleBlock(static_cast<StyleBlockNode *>(node));
    case NodeType::STYLE_PROPERTY:
        return visitarStyleProperty(static_cast<StylePropertyNode *>(node));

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
    case NodeType::TRY:
        return visitarTry(static_cast<TryNode *>(node));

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
        asyncContext->pump();
        tempoRuntime.esperar(0);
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
    while (tempoRuntime.temTimersAtivos() && !TimeRuntime::paradaFoiSolicitada())
    {
        tempoRuntime.esperar(1);
        asyncContext->pump();
    }
    if (TimeRuntime::paradaFoiSolicitada()) tempoRuntime.cancelarTodos();
    asyncContext->drain();
}

void Interpreter::aguardarAsync() { asyncContext->drain(); }

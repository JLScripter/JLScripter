#include "runtime/execution/execution_engine.hpp"
#include "runtime/execution/exit_status.hpp"
#include "runtime/execution/preview_session.hpp"
#include "diagnostics/runtime_error.hpp"

#include "network/http/server/http_server.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "runtime/time/time_runtime.hpp"
#include "runtime/modules/integration_registry.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <algorithm>
#ifndef _WIN32
#include <csignal>
#endif

#ifdef _WIN32
#include <windows.h>
#ifdef VOID
#undef VOID
#endif
#endif

namespace
{
    bool isDisplayExpression(NodeType type)
    {
        switch (type)
        {
        case NodeType::NUMBER:
        case NodeType::DURATION:
        case NodeType::COLOR:
        case NodeType::STRING:
        case NodeType::BOOLEAN:
        case NodeType::NULL_NODE:
        case NodeType::LIST:
        case NodeType::OBJECT:
        case NodeType::MEMBER:
        case NodeType::INDEX:
        case NodeType::IDENTIFIER:
        case NodeType::BINARY:
        case NodeType::UNARY:
        case NodeType::CALL:
        case NodeType::METHOD_CALL:
            return true;
        default:
            return false;
        }
    }

#ifdef _WIN32
    BOOL WINAPI executionControlHandler(DWORD event)
    {
        if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
            return FALSE;
        TimeRuntime::solicitarParada();
        HttpServer::solicitarParada();
        return TRUE;
    }

    class ScopedControlHandler
    {
    public:
        ScopedControlHandler() { SetConsoleCtrlHandler(executionControlHandler, TRUE); }
        ~ScopedControlHandler() { SetConsoleCtrlHandler(executionControlHandler, FALSE); }
    };
#else
    void executionSignal(int)
    {
        TimeRuntime::solicitarParada();
        HttpServer::solicitarParada();
    }
    class ScopedControlHandler
    {
        struct sigaction previous{};
        bool active = false;

    public:
        ScopedControlHandler()
        {
            struct sigaction action{};
            action.sa_handler = executionSignal;
            sigemptyset(&action.sa_mask);
            active = sigaction(SIGINT, &action, &previous) == 0;
        }
        ~ScopedControlHandler()
        {
            if (active)
                sigaction(SIGINT, &previous, nullptr);
        }
    };
#endif
}

void ExecutionEngine::resetSession()
{
    interpreter.reset();
    interpreter = std::make_unique<Interpreter>(restrictedExecution);
    interpreter->setSessionNodeLimit(nodeLimit);
    adoptedSourceBytes = adoptedNodes = 0;
}
void ExecutionEngine::setSessionLimits(std::size_t sourceBytes, std::size_t astNodes)
{
    sourceLimit = sourceBytes;
    nodeLimit = astNodes;
    interpreter->setSessionNodeLimit(astNodes);
}

ExecutionResult ExecutionEngine::executeFile(const std::filesystem::path &inputPath,
                                             const ExecutionOptions &options)
{
    // A file is a program, not another REPL statement. Its interpreter owns all
    // imports, AST, closures and native resources and is released after the run.
    // Keep the host's interactive bindings untouched, including on parse errors.
    ExecutionEngine program(restrictedExecution);
    program.setSessionLimits(sourceLimit, nodeLimit);
    return program.executeFileInContext(inputPath, options);
}

ExecutionResult ExecutionEngine::executeFileInSession(const std::filesystem::path &inputPath,
                                                       const ExecutionOptions &options)
{
    // JLShell's `.load` is an interactive import: declarations and module
    // state intentionally remain available to later REPL commands.
    return executeFileInContext(inputPath, options);
}

ExecutionResult ExecutionEngine::executeFileInContext(const std::filesystem::path &inputPath,
                                                      const ExecutionOptions &options)
{
    ExecutionResult result;
    std::error_code error;
    std::filesystem::path path = std::filesystem::absolute(inputPath, error);
    if (!error)
        path = std::filesystem::weakly_canonical(path, error);
    if (error || !std::filesystem::is_regular_file(path))
    {
        result.sourceName = inputPath.u8string();
        result.error = "Arquivo nao encontrado: " + inputPath.u8string();
        result.diagnostic = JLError::analisar(result.error, result.sourceName);
        return result;
    }
    if (path.extension() != ".jls")
    {
        result.sourceName = path.u8string();
        result.error = "Extensao nao executavel como codigo-fonte: " + path.extension().u8string();
        result.diagnostic = JLError::analisar(result.error, result.sourceName);
        return result;
    }

    RuntimePreview::FileSession previewSession(path.u8string());
    for (;;)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            result.sourceName = path.u8string();
            result.error = "Nao foi possivel ler o arquivo: " + path.u8string();
            result.diagnostic = JLError::analisar(result.error, result.sourceName);
            return result;
        }
        if (sourceLimit && std::filesystem::file_size(path) > sourceLimit - std::min(sourceLimit, adoptedSourceBytes))
        {
            result.sourceName = path.u8string();
            result.error = "Limite de codigo da sessao atingido. Use .reset antes de carregar mais codigo.";
            result.diagnostic = JLError::analisar(result.error, result.sourceName);
            return result;
        }
        const std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
        try
        {
            return executeSource(source, path.u8string(), options);
        }
        catch (const RuntimePreview::ReloadRequested &)
        {
            // Release callbacks, timers, servers, scopes and AST before restart.
            // Repeated refreshes loop here; they do not grow the C++ call stack.
            resetSession();
        }
    }
}

ExecutionResult ExecutionEngine::executeSource(const std::string &source, const std::string &sourceName,
                                               const ExecutionOptions &options)
{
    jls::execution::ExitStatusScope exitStatus;
    ExecutionResult result;
    result.source = source;
    result.sourceName = sourceName;
    try
    {
        if (sourceLimit && source.size() > sourceLimit - std::min(sourceLimit, adoptedSourceBytes))
            throw std::runtime_error("Limite de codigo da sessao atingido. Use .reset.");
        const auto oldContext = jls::packages::IntegrationRegistry::context();
        struct RestoreContext
        {
            std::filesystem::path previous;
            ~RestoreContext() { jls::packages::IntegrationRegistry::setContext(previous); }
        } restore{oldContext};
        if (!sourceName.empty() && sourceName.front() != '<')
            jls::packages::IntegrationRegistry::setContext(std::filesystem::absolute(std::filesystem::u8path(sourceName)).parent_path());
        TimeRuntime::limparParadaSolicitada();
        HttpServer::limparParadaSolicitada();
        Lexer lexer(source);
        Parser parser(lexer.analisar());
        std::vector<ASTNode *> tree = parser.analisar();
        auto nodes = parser.liberarNos();
        if (nodeLimit && nodes.size() > nodeLimit - std::min(nodeLimit, adoptedNodes))
            throw std::runtime_error("Limite de AST da sessao atingido. Use .reset.");
        adoptedSourceBytes += source.size();
        adoptedNodes += nodes.size();
        interpreter->adotarNos(std::move(nodes));
        const bool display = options.captureLastExpression && !tree.empty() && isDisplayExpression(tree.back()->tipo);
        ScopedControlHandler controlHandler;
        result.value = interpreter->executar(tree, sourceName);
        if (options.waitForAsync)
        {
            interpreter->aguardarAsync();
            if (interpreter->temTimersAtivos())
                interpreter->aguardarTimers();
            if (interpreter->temServidoresAtivos())
                interpreter->aguardarServidores();
        }
        result.interrupted = TimeRuntime::paradaFoiSolicitada() || HttpServer::paradaSolicitada();
        result.exitCode = result.interrupted ? 130 : jls::execution::applicationExitCode;
        result.success = !result.interrupted;
        result.hasDisplayValue = display && result.value.tipo != ValueType::NULL_VALUE &&
                                 result.value.tipo != ValueType::VOID;
    }
    catch (const JLRuntimeError &error)
    {
        result.error = error.what();
        result.diagnostic = JLError::analisar(error, sourceName);
    }
    catch (const std::exception &error)
    {
        result.error = error.what();
        result.diagnostic = JLError::analisar(result.error, sourceName);
    }
    if (TimeRuntime::paradaFoiSolicitada() || HttpServer::paradaSolicitada())
    {
        result.interrupted = true;
        result.success = false;
        result.exitCode = 130;
        result.hasDisplayValue = false;
    }
    return result;
}

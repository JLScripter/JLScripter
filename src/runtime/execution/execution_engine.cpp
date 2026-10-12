#include "runtime/execution/execution_engine.hpp"
#include "diagnostics/runtime_error.hpp"

#include "network/http/server/http_server.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "runtime/time/time_runtime.hpp"
#include "runtime/modules/integration_registry.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>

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
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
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
class ScopedControlHandler {};
#endif
}

ExecutionResult ExecutionEngine::executeFile(const std::filesystem::path& inputPath,
                                             const ExecutionOptions& options)
{
    ExecutionResult result;
    std::error_code error;
    std::filesystem::path path = std::filesystem::absolute(inputPath, error);
    if (!error) path = std::filesystem::weakly_canonical(path, error);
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

    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        result.sourceName = path.u8string();
        result.error = "Nao foi possivel ler o arquivo: " + path.u8string();
        result.diagnostic = JLError::analisar(result.error, result.sourceName);
        return result;
    }
    const std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return executeSource(source, path.u8string(), options);
}

ExecutionResult ExecutionEngine::executeSource(const std::string& source, const std::string& sourceName,
                                               const ExecutionOptions& options)
{
    ExecutionResult result;
    result.source = source;
    result.sourceName = sourceName;
    try
    {
        const auto oldContext = jls::packages::IntegrationRegistry::context();
        struct RestoreContext { std::filesystem::path previous; ~RestoreContext() { jls::packages::IntegrationRegistry::setContext(previous); } } restore{oldContext};
        if (!sourceName.empty() && sourceName.front() != '<')
            jls::packages::IntegrationRegistry::setContext(std::filesystem::absolute(std::filesystem::u8path(sourceName)).parent_path());
        TimeRuntime::limparParadaSolicitada();
        HttpServer::limparParadaSolicitada();
        Lexer lexer(source);
        Parser parser(lexer.analisar());
        std::vector<ASTNode*> tree = parser.analisar();
        interpreter.adotarNos(parser.liberarNos());
        const bool display = options.captureLastExpression && !tree.empty() && isDisplayExpression(tree.back()->tipo);
        ScopedControlHandler controlHandler;
        result.value = interpreter.executar(tree, sourceName);
        if (options.waitForAsync)
        {
            if (interpreter.temTimersAtivos()) interpreter.aguardarTimers();
            if (interpreter.temServidoresAtivos()) interpreter.aguardarServidores();
        }
        result.interrupted = TimeRuntime::paradaFoiSolicitada() || HttpServer::paradaSolicitada();
        result.exitCode = result.interrupted ? 130 : 0;
        result.success = !result.interrupted;
        result.hasDisplayValue = display && result.value.tipo != ValueType::NULL_VALUE &&
            result.value.tipo != ValueType::VOID;
    }
    catch (const JLRuntimeError& error)
    {
        result.error = error.what();
        result.diagnostic = JLError::analisar(error, sourceName);
    }
    catch (const std::exception& error)
    {
        result.error = error.what();
        result.diagnostic = JLError::analisar(result.error, sourceName);
    }
    return result;
}

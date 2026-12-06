#ifndef TERMINAL_HPP
#define TERMINAL_HPP

#include <string>
#include <vector>

#include "runtime/execution/execution_engine.hpp"
#include "tooling/package/package.hpp"
#include "application/ai/jlai_engine.hpp"
#include "application/cli/repl_history.hpp"
#include "application/cli/terminal/terminal_output.hpp"
#include "application/cli/terminal/terminal_backend.hpp"
#include "application/cli/command_router.hpp"
#include "application/cli/repl/prompt_renderer.hpp"
#include "application/cli/bridge/local_bridge.hpp"

#define JLS_NAME "JLScripter"
#include "jls_version.hpp"

class Terminal
{
private:
    ExecutionEngine executionEngine;

    bool debugMode = false;
    bool jlaiMode = false;
    std::vector<std::string> historico;
    ReplHistory persistentHistory;
    jls::terminal::TerminalOutput* interactiveOutput = nullptr;
    bool editorMode = false;
    bool lastInputDirect = false;
    std::string lastLoadedFile;
    bool lastLoadedKeepsSession = false;
    jls::repl::PromptRenderer promptRenderer;
    jls::bridge::LocalBridge localBridge;
    jls::bridge::Message pendingBridgeRequest;
    bool bridgeAllowed = false;
    std::shared_ptr<jls::terminal::TerminalInputState> inputState = std::make_shared<jls::terminal::TerminalInputState>();
    std::unique_ptr<jls::terminal::TerminalBackend> inputBackend;

    void banner();
    void ajuda(const std::string& command = "");
    void versao();
    void info();
    void mostrarHistorico();
    void limpar();
    void carregarArquivo(const std::string& caminho);
    void debug();
    enum class CommandResult { Code, Handled, Exit };
    CommandResult comando(const std::string& linha);
    CommandRouter commandsRegistry();
    int executarLinha(const std::string& codigo, const std::string& arquivo = "", bool exibirResultado = false);
    std::string lerLinhaComNavegacao(const std::string& prompt, const std::string& initialPaste);

public:
    Terminal();
    void iniciar();
    int executarArquivo(const std::string& caminho, bool manterSessao = false);
};

#endif

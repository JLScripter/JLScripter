#include "application/cli/terminal.hpp"
#include "application/cli/jls_cli.hpp"
#include "diagnostics/jerror.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/lexer/keywords.hpp"
#include "frontend/parser/parser.hpp"
#include "application/cli/console.hpp"
#include "application/cli/console_win32.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/ai/jlai_engine.hpp"
#include "application/ai/jlai_renderer.hpp"
#include "application/ai/jlai_locator.hpp"
#include "std/json/json_parser.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/module.hpp"
#include "runtime/execution/preview_session.hpp"
#include "application/cli/source_completeness.hpp"
#include "application/cli/registry_shell.hpp"
#include "application/cli/repl/line_editor.hpp"
#include "application/cli/repl/completion_engine.hpp"
#include "application/cli/repl/syntax_highlight.hpp"
#include "application/cli/repl/package_completion.hpp"
#include "application/cli/system/system_companion.hpp"
#include "application/cli/repl/diagnostic_renderer.hpp"
#include "application/cli/terminal/shell_state.hpp"
#include "tooling/package/package_metadata.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <vector>
#include <cctype>
#include <thread>
#include <map>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
    struct BridgeExecutionGuard {
        jls::bridge::LocalBridge & bridge;
        explicit BridgeExecutionGuard(jls::bridge::LocalBridge & value): bridge(value) {
            bridge.setExecuting(true);
        }
        ~BridgeExecutionGuard() {
            bridge.setExecuting(false);
        }
    };
    const std::vector < std::string > & comandosJlsAiRegistrados() {
        static const std::vector < std::string > comandos = [] {
            std::vector < std::string > resultado;
            try {
                const auto script = JlaiLocator::encontrarScript();
                if (script.empty()) return resultado;
                const auto caminho = script.parent_path() / "data" / "commands.json";
                jls::packages::JsonDocument document(jls::packages::readText(caminho, 1024 * 1024));
                const auto & raiz = document.value;
                if (raiz.tipo != ValueType::OBJECT ||!raiz.objeto ||!raiz.objeto->existe("commands"))
                return resultado;
                Value listaComandos = raiz.objeto->obter("commands");
                if (listaComandos.tipo != ValueType::LISTA ||!listaComandos.lista)
                return resultado;
                for (const Value & item: listaComandos.lista->valores) {
                    if (item.tipo != ValueType::OBJECT ||!item.objeto ||!item.objeto->existe("names"))
                    continue;
                    Value nomes = item.objeto->obter("names");
                    if (nomes.tipo != ValueType::LISTA ||!nomes.lista)
                    continue;
                    for (const Value & nome: nomes.lista->valores)
                    if (resultado.size() < 1000 && nome.tipo == ValueType::STRING && nome.texto.size() <= 128 && nome.texto == jls::repl::safeMetadata(nome.texto))
                    resultado.push_back(nome.texto);
                }
            }
            catch (...) {
        }
        return resultado;
    }
    ();
    return comandos;
}
}

Terminal::Terminal() {
    TerminalConsole::inicializar();
}

void Terminal::banner() {
    const auto settings = ConfigManager::carregar().terminal;
    const auto & context = promptRenderer.context(settings.gitContext);
    #ifdef _WIN32
    SetConsoleTitleW(L"JLScript - JLShell");
    #endif
    std::cout << ThemeManager::aplicar(ColorToken::Title,
        "JLScript " JLS_VERSION " | JLShell") << '\n'
    << "Runtime " JLS_ARCH " | Projeto: " << jls::repl::safeMetadata(context.project) << '\n'
    << ThemeManager::aplicar(ColorToken::Path, jls::repl::safeMetadata(context.cwd.u8string())) << '\n';
    const std::string help = ".help: comandos | .ai: JLS AI | .system help: computador\n\n";
    if (settings.effectsEnabled && settings.typing && settings.effectsSpeed != "off")
    for (char c: help) {
        std::cout << c << std::flush;
        std::this_thread::sleep_for(std::chrono::milliseconds(settings.effectsSpeed == "fast"?1: settings.effectsSpeed == "relaxed"?8: 3));
    }
    else std::cout << help;
}

void Terminal::ajuda(const std::string & command) {
    std::cout << "\nJLShell - comandos\n";
    const auto registry = commandsRegistry();
    const auto query =!command.empty() && registry.contains("." + command)?"." + command: command;
    if (command.empty()) {
        std::map < std::string,
        std::vector < std::string >> groups;
        for (const auto & entry: registry.commands()) groups[entry.category].push_back(entry.name);
        for (const auto & group: groups) {
            std::cout << ThemeManager::aplicar(ColorToken::Title, group.first) << '\n';
            std::string row = "  ";
            const int width = std::max(30, TerminalConsole::obterLargura() - 2);
            for (const auto & name: group.second) {
                if (row.size() > 2 && jls::repl::unicode::width(row + name) > width) {
                    std::cout << row << '\n';
                    row = "  ";
                }
                row += name + "  ";
            }
            std::cout << row << '\n';
        }
        std::cout << "\n.help <comando|categoria>: descricao, uso e opcoes.\n";
    }
    else if (!registry.writeHelp(std::cout, query))
    TerminalConsole::erro("Comando/categoria nao encontrado: " + jls::repl::safeMetadata(command));
    if (!command.empty()) return;
    std::cout << "\nEdicao: setas, Home/End, Delete, Ctrl+setas\n"
    << "Tab/Ctrl+Space: completar | Ctrl+R: historico | Ctrl+L: limpar\n"
    << "Ctrl+C: cancelar/interromper | Ctrl+D/Ctrl+Z: sair ou executar .editor\n"
    << "Use jls <comando> --help para opcoes da CLI.\n\n";
}

void Terminal::versao() {
    std::cout << "\n"
    << ThemeManager::aplicar(ColorToken::Success, "JLScript v" JLS_VERSION " | JLShell v" JLS_VERSION) << "\n\n";
}

void Terminal::info() {
    const auto config = ConfigManager::carregar();
    const auto & context = promptRenderer.context(config.terminal.gitContext);
    const auto safe = jls::repl::safeMetadata;
    std::cout << "\nJLShell " JLS_VERSION "\n"
    << "Runtime: disponivel\n"
    << "Diretorio: " << safe(context.cwd.u8string()) << '\n'
    << "Projeto: " << context.project << '\n'
    << "Branch: " <<(context.branch.empty()?"(indisponivel)": context.branch) << '\n'
    << "Host: " << jls::terminal::TerminalBackend::detect().name() << '\n'
    << "Tema: " <<(config.terminal.theme == "inherit"?config.tema: config.terminal.theme) << '\n'
    << "Debug: " <<(debugMode?"sim": "nao") << '\n'
    << "JLS_AI: " <<(JlaiEngine::estaDisponivel()?"disponivel localmente": "indisponivel") << '\n'
    << "Modo AI: " <<(jlaiMode?"ativo": "inativo") << '\n'
    << "Registry: estado remoto nao consultado\n"
    << "VS Code: " <<(localBridge.status().connected?"conectado": "sem handshake local") << '\n'
    << "Workspace: " << safe(localBridge.status().workspace.u8string()) << '\n'
    << "Controle remoto: desativado\n\n";
}

void Terminal::mostrarHistorico() {
    std::cout << "\n"
    << ThemeManager::aplicar(ColorToken::Title, "=== HISTORICO DE COMANDOS ===") << "\n";
    if (historico.empty()) {
        TerminalConsole::aviso("Nenhum comando foi executado nesta sessao.");
        return;
    }

    for (size_t i = 0; i < historico.size(); ++i) {
        std::cout << ThemeManager::aplicar(ColorToken::Secondary,
            "[" + std::to_string(i + 1) + "] ")
        << historico[i] << "\n";
    }
    std::cout << "\n";
}

void Terminal::limpar() {
    TerminalConsole::limpar();
    localBridge.clearScreen();
}

void Terminal::carregarArquivo(const std::string & caminho) {
    if (caminho.empty()) {
        TerminalConsole::erro("Nenhum arquivo foi informado. Uso: .load arquivo.jls");
        return;
    }

    executarArquivo(caminho);
}

void Terminal::debug() {
    debugMode =!debugMode;
    if (debugMode)
    TerminalConsole::sucesso("Modo Debug ATIVADO. Tokens, AST e detalhes da execucao serao exibidos.");
    else
    TerminalConsole::aviso("Modo Debug DESATIVADO.");
}

int Terminal::executarLinha(const std::string & codigo, const std::string & arquivo,
    bool exibirResultado) {
    jls::terminal::ShellActivity activity(jls::terminal::ShellState::Busy);
    BridgeExecutionGuard execution(localBridge);
    if (inputBackend) inputBackend->activateExecution();
    if (codigo.empty())
    return 0;
    if (debugMode) {
        TerminalConsole::info("Executando codigo" +(arquivo.empty()?std::string {
        }
        : " de " + arquivo));
}

ExecutionOptions options;
options.captureLastExpression = exibirResultado;
options.verbose = debugMode;
ExecutionResult result = executionEngine.executeSource(codigo, arquivo, options);
if (result.success) {
    if (result.hasDisplayValue)
    std::cout << result.value.toString() << "\n";
    if (debugMode)
    TerminalConsole::sucesso("Execucao concluida.");
    return 0;
}
if (result.interrupted) {
    TerminalConsole::aviso("Execucao interrompida por Ctrl+C.");
    return 130;
}
JLError::salvarUltimoErro(result.diagnostic, codigo);
jls::repl::ReplDiagnosticRenderer::render(result.diagnostic, codigo);
if (ConfigManager::carregar().terminal.companion && ConfigManager::carregar().terminal.companionLevel != "quiet" && result.diagnostic.code != JLErrorCode::DEVICE_CONNECTION)
std::cerr << ThemeManager::aplicar(ColorToken::AI,
    "Dica: use 'jls ai error' para explicar este erro.\n");
return result.exitCode;
}

Terminal::CommandResult Terminal::comando(const std::string & linha) {
    if (linha.size() > 1 && linha.front() == '!' && std::isspace(static_cast < unsigned char >(linha[1]))) {
        if (!ConfigManager::carregar().terminal.externalCommands)
        throw std::runtime_error("Comandos externos desativados: terminal.externalCommands=false.");
        const jls::system::RequestContext request {
            lastInputDirect?jls::system::Origin::UserTyped: jls::system::Origin::RedirectedInput,
            true,
            lastInputDirect,
            false
        };
        const int status = jls::system::SystemCompanion::external(linha.substr(1), request);
        if (status) TerminalConsole::aviso("Comando externo finalizado com codigo " + std::to_string(status) + ".");
        return CommandResult::Handled;
    }
    if (RegistryShell::reconhece(linha)) {
        try {
            auto args = commandWords(linha);
            args.erase(args.begin());
            RegistryShell::executar(args);
        }
        catch (const std::exception & erro) {
            TerminalConsole::erro(erro.what());
        }
        return CommandResult::Handled;
    }
    if (linha == "jlai" || linha == "jlsai") {
        jls::terminal::ShellActivity activity(jls::terminal::ShellState::AI);
        // Use the same inherited console and live model stream as `jls ai`.
        // The former capture/spinner path overlapped consent and input prompts.
        jlaiMode = false;
        ConsoleWin32::configurarModoExecucao();
        JlaiEngine::executarComando({
            "chat"
            });
        return CommandResult::Handled;
    }

    if (linha.rfind("jlai ", 0) == 0 || linha.rfind("jlsai ", 0) == 0) {
        jls::terminal::ShellActivity activity(jls::terminal::ShellState::AI);
        const size_t inicio = linha.rfind("jlsai ", 0) == 0?6: 5;
        const std::string pergunta = linha.substr(inicio);
        if (pergunta == "error" || pergunta == "erro") {
            JlaiResponse resp = JlaiEngine::explicarUltimoErro();
            if (resp.sucesso)
            JlaiRenderer::imprimirResposta(resp);
            else
            TerminalConsole::aviso(resp.erroDetalhe);
        }
        else {
            ConsoleWin32::configurarModoExecucao();
            JlaiEngine::executarComando(commandWords(pergunta));
        }
        return CommandResult::Handled;
    }

    auto registry = commandsRegistry();
    const auto firstStart = linha.find_first_not_of(" \t");
    if (firstStart == std::string::npos) return CommandResult::Code;
    const auto firstEnd = linha.find_first_of(" \t", firstStart);
    const auto first = linha.substr(firstStart,
        firstEnd == std::string::npos?std::string::npos: firstEnd - firstStart);
    if (first.front() != '.' && first != "jls" && first != "lib" &&!registry.contains(first)) {
        // Suggest only command-shaped input; valid expressions still reach the runtime.
        if (firstEnd != std::string::npos && registry.contains("." + first)) {
            const auto tail = linha.substr(firstEnd + 1);
            if (!tail.empty() && std::isalpha(static_cast < unsigned char >(tail.front())) && tail.find_first_of("=();{}[]\"'") == std::string::npos) {
                TerminalConsole::aviso("Comando nao reconhecido. Voce quis dizer '." + linha.substr(firstStart) + "'? (nao executado)");
                return CommandResult::Handled;
            }
        }
        return CommandResult::Code;
    }
    auto arguments = first == ".time" && firstEnd != std::string::npos?
    std::vector < std::string > {
        ".time",
        linha.substr(firstEnd + 1)
    }
    : commandWords(linha);
    if (arguments.empty()) return CommandResult::Code;
    if (arguments[0] == "jls") {
        arguments.erase(arguments.begin());
        if (arguments.empty() || arguments[0] == "repl") {
            TerminalConsole::aviso("O JLShell ja esta aberto. Use .help.");
            return CommandResult::Handled;
        }
        JlsCli(* this).executar(arguments);
        return CommandResult::Handled;
    }
    if (arguments[0] == "lib") {
        TerminalConsole::aviso("O comando 'lib' foi substituido pelos comandos de pacotes. O alias continua disponivel.");
        arguments.erase(arguments.begin());
        if (arguments.empty()) arguments.push_back("list");
        if (arguments[0] == "remove") arguments[0] = "uninstall";
        JlsCli(* this).executar(arguments);
        return CommandResult::Handled;
    }
    if (registry.contains(arguments[0])) {
        const int status = registry.dispatch(arguments[0], arguments);
        return status ==- 100?CommandResult::Exit: CommandResult::Handled;
    }
    if (arguments[0].front() == '.') {
        const auto suggestion = registry.suggestion(arguments[0]);
        TerminalConsole::erro("Comando '" + jls::repl::safeMetadata(arguments[0]) + "' nao encontrado." +
            (suggestion.empty()?"": "\nVoce quis dizer '" + suggestion + "'?"));
        return CommandResult::Handled;
    }
    return CommandResult::Code;
}

std::string Terminal::lerLinhaComNavegacao(const std::string & prompt, const std::string & initialPaste) {
    jls::terminal::ShellActivity activity(jls::terminal::ShellState::WaitingInput);
    using namespace jls::repl;
    const auto settings = ConfigManager::carregar().terminal;
    std::vector < std::string > names;
    const auto registry = commandsRegistry();
    for (const auto & entry: registry.commands()) {
        names.push_back(entry.name);
        names.insert(names.end(), entry.aliases.begin(), entry.aliases.end());
    }
    auto metadata = registry.commands();
    for (auto entry: JlsCli(* this).commandMetadata()) {
        names.push_back("jls " + entry.name);
        entry.name = "jls " + entry.name;
        entry.aliases.clear();
        metadata.push_back(std::move(entry));
    }
    for (const auto & command: comandosJlsAiRegistrados()) {
        names.push_back(".ai " + command);
        names.push_back("jlai " + command);
        names.push_back("jlsai " + command);
    }
    names.insert(names.end(), {
        "jls",
        "lib",
        "jlai",
        "jlsai"
        });
    CompletionEngine completion(
        [this](const std::string & receiver) {
            return executionEngine.completionCandidates(receiver);
        },
        jlaiMode?comandosJlsAiRegistrados(): names, localPackageNames,
        jlaiMode?std::vector < CliCommand > {
    }
    : metadata, historico,
    [this](const std::string & name)->std::string {
        if (name.front() == '#') return "Module";
        if (Keywords::existe(name)) return "Keyword";
        const auto dot = name.find('.');
        if (dot != std::string::npos) {
            try {
                auto value = executionEngine.sessionValue(name.substr(0, dot));
                std::size_t start = dot + 1;
                for (;;) {
                    const auto next = name.find('.', start);
                    const auto member = name.substr(start,
                        next == std::string::npos?next: next - start);
                    if (value.tipo == ValueType::MODULE && value.modulo) value = value.modulo->obter(member);
                    else if (value.tipo == ValueType::OBJECT && value.objeto) value = value.objeto->obter(member);
                    else return "Method"; // No native getter or user code is evaluated.
                    if (next == std::string::npos) return value.tipo == ValueType::FUNCTION?"Method": "Property";
                    start = next + 1;
                }
            } catch (const std::exception &) {
                return "Method";
            }
        }
        for (const auto & binding: executionEngine.sessionBindings()) if (binding.name == name)
        return binding.type == "function"?"Function": binding.module?"Module": "Variable";
        return "Function";
    });
const auto builtins = Builtin::nomes();
const auto commandNames = bridgeAllowed?names: std::vector < std::string > {
};
std::vector < std::string > bindings;
for (const auto & binding: executionEngine.sessionBindings()) bindings.push_back(binding.name);
ReplLineEditor editor(* interactiveOutput, historico, [&](const auto & text, std::size_t cursor) {
    return completion.complete(text, cursor);
    }, settings.syntaxHighlight &&!jlaiMode?LineRenderer::Highlighter([
        builtins,
        commandNames,
        bindings
    ](const auto & text, bool inputStart) {
        return highlightSource(text, builtins,
            inputStart?commandNames: std::vector < std::string > {
        }, bindings);
    })
: LineRenderer::Highlighter {
},
inputState, inputBackend.get());
EditorOptions options;
options.initialPaste = initialPaste;
options.onClear = [this] {
    localBridge.clearScreen();
};
options.inlineSuggestions = settings.inlineSuggestions &&!ThemeManager::isNoColor();
options.completionMenu = settings.completionMenu;
options.followInput = settings.scrollFollowInput;
options.acceptRight = settings.acceptSuggestionRight;
options.bracketMatching = settings.bracketMatching;
options.executeOnEof = editorMode;
options.service = [this](bool idle) {
    const bool permitted = idle && bridgeAllowed;
    if (!localBridge.take(pendingBridgeRequest, permitted)) return false;
    if (permitted) return true;
    localBridge.reply(pendingBridgeRequest, 1, "JLShell ocupado com uma entrada ou bloco.");
    return false;
};
const auto result = editor.read(prompt, options);
localBridge.setIdle(false);
lastInputDirect = inputBackend && inputBackend->capabilities().interactive &&!result.pasted;
if (result.kind == LineReadResult::Kind::Cancel)
return std::string(1, '\x03');
if (result.kind == LineReadResult::Kind::Eof)
return std::string(1, '\x04');
if (result.kind == LineReadResult::Kind::ExecuteBlock)
return std::string(1, '\x04') + result.text;
if (result.kind == LineReadResult::Kind::Service)
return std::string(1, '\x05');
return result.text;
}

void Terminal::iniciar() {
    jls::terminal::TerminalOutput output;
    interactiveOutput = & output;
    inputBackend = jls::terminal::TerminalBackend::create(inputState);
    struct RestoreOutput {
        Terminal & terminal;
        ~RestoreOutput() {
            // Join/cancel native producers while the output coordinator and
            // original terminal modes still exist.
            try {
                terminal.executionEngine.resetSession();
            } catch (const std::exception &) {
        }
        terminal.inputBackend.reset();
        terminal.interactiveOutput = nullptr;
    }
}
restore {
    * this
};
executionEngine.setSessionLimits(16 * 1024 * 1024, 200000);
localBridge.start(inputBackend->capabilities().interactive && ConfigManager::carregar().terminal.vscodeBridge);
persistentHistory.configure(ConfigManager::carregar().terminal.history,
    ConfigManager::carregar().terminal.historyLimit);
persistentHistory.load();
historico = persistentHistory.entries();
if (inputBackend->capabilities().interactive) banner();
std::string block;
std::deque<std::string> pendingCommands;
while (true) {
    try {
        const auto settings = ConfigManager::carregar().terminal;
        persistentHistory.configure(settings.history, settings.historyLimit);
        historico = persistentHistory.entries();
        const auto lines = static_cast < std::size_t >(std::count(block.begin(), block.end(),
            '\n'));
        const auto prompt = promptRenderer.render(settings, jlaiMode, debugMode, lines, editorMode,
            inputBackend->columns());
        bridgeAllowed = block.empty() && !editorMode && !jlaiMode && pendingCommands.empty();
        std::string initialPaste;
        if (!pendingCommands.empty()) {
            initialPaste = std::move(pendingCommands.front());
            pendingCommands.pop_front();
        }
        auto line = lerLinhaComNavegacao(prompt, initialPaste);
        if (line == std::string(1, '\x05')) {
            std::string error;
            if (!localBridge.validateRun(pendingBridgeRequest,
                error)) localBridge.reply(pendingBridgeRequest, 1, error);
            else {
                const int status = executarArquivo(pendingBridgeRequest.path, true);
                localBridge.reply(pendingBridgeRequest, status,
                    status?"O runtime finalizou com erro. Consulte o terminal.": "");
            }
            continue;
        }
        if (line == std::string(1, '\x03')) {
            pendingCommands.clear();
            block.clear();
            editorMode = false;
            continue;
        }
        if (line == ".break") {
            block.clear();
            editorMode = false;
            continue;
        }
        const bool executeBlock =!line.empty() && line.front() == '\x04' && editorMode;
        if (!line.empty() && line.front() == '\x04') {
            if (!executeBlock) break;
            line.erase(0, 1);
            editorMode = false;
        }
        if (jlaiMode) {
            const auto words = commandWords(line);
            if (words.size() == 1) {
                const auto & name = words.front();
                if (name == "clear" || name == "limpar" || name == "cls") {
                    limpar();
                    continue;
                }
                if (name == "exit" || name == "sair" || name == ".exit" || name == ".ai" ||
                    name == "quit" || name == ".quit" || name == ".sair") {
                    jlaiMode = false;
                    continue;
                }
            }
            comando("jlai " + line);
            continue;
        }
        if (block.empty() &&!executeBlock &&!editorMode) {
            if (line.empty()) continue;
            const auto newline = line.find('\n');
            if (newline != std::string::npos) {
                const auto start = line.find_first_not_of(" \t\r\n");
                if (start == std::string::npos) continue;
                const auto end = line.find_first_of(" \t\r\n", start);
                const auto command = line.substr(start, end - start);
                auto registry = commandsRegistry();
                if (registry.contains(command) || command == "jls" || command == "lib") {
                    std::istringstream pastedLines(line);
                    std::string pastedCommand;
                    std::deque<std::string> batch;
                    while (std::getline(pastedLines, pastedCommand))
                        if (pastedCommand.find_first_not_of(" \t\r") != std::string::npos)
                            batch.push_back(std::move(pastedCommand));
                    if (batch.size() > 1) {
                        pendingCommands.insert(pendingCommands.begin(),
                                               std::make_move_iterator(batch.begin()),
                                               std::make_move_iterator(batch.end()));
                        TerminalConsole::info("Comandos colados. Revise e pressione Enter para executar cada linha. Ctrl+C cancela os restantes.");
                        continue;
                    }
                    line = std::move(batch.front());
                }
            }
            const auto handled = comando(line);
            if (handled != CommandResult::Code) {
                persistentHistory.add(line);
                historico = persistentHistory.entries();
                if (handled == CommandResult::Exit) break;
                continue;
            }
        }
        if (block.size() + line.size() > 1024 * 1024) {
            TerminalConsole::erro("Bloco excede 1 MiB. Use um arquivo .jls.");
            block.clear();
            editorMode = false;
            continue;
        }
        block += line + "\n";
        if (editorMode) continue;
        if (executeBlock || SourceCompleteness::classify(block) != SourceState::Incomplete) {
            persistentHistory.add(block);
            historico = persistentHistory.entries();
            ConsoleWin32::configurarModoExecucao();
            executarLinha(block, "<repl>", true);
            block.clear();
        }
    } catch (const std::exception & error) {
        jls::terminal::ShellActivity activity(jls::terminal::ShellState::Error);
        block.clear();
        editorMode = false;
        TerminalConsole::erro(jls::repl::safeMetadata(error.what()));
    }
}
}

int Terminal::executarArquivo(const std::string & caminho, bool manterSessao) {
    jls::terminal::ShellActivity activity(jls::terminal::ShellState::Busy);
    BridgeExecutionGuard execution(localBridge);
    if (inputBackend) inputBackend->activateExecution();
    if (caminho.empty())
    return 2;

    lastLoadedFile = std::filesystem::absolute(std::filesystem::u8path(caminho)).u8string();
    lastLoadedKeepsSession = manterSessao;
    if (debugMode)
    TerminalConsole::info("Executando arquivo: " + jls::repl::safeMetadata(caminho));
    ConsoleWin32::configurarModoExecucao();
    jls::repl::LineBuffer previewInput;
    std::unique_ptr < jls::repl::LineRenderer > previewLine;
    RuntimePreview::HostService previewService(inputBackend && inputBackend->capabilities().interactive?
        std::function < void() >([&] {
            using jls::terminal::Key;
                if (!previewLine) {
                    inputBackend->activateInput();
                    previewLine = std::make_unique < jls::repl::LineRenderer >(interactiveOutput->direct(),
                        
                        inputBackend->capabilities().ansi);
                    previewLine->draw("preview> ", previewInput, inputBackend->columns());
                }
                for (int count = 0; count < 32 && inputBackend->hasPendingInput(); ++count) {
                    const auto event = inputBackend->read();
                    if (event.key == Key::Text) previewInput.insert(event.text);
                    else if (event.key == Key::Backspace) previewInput.backspace();
                    else if (event.key == Key::Left) previewInput.left();
                    else if (event.key == Key::Right) previewInput.right();
                    else if (event.key == Key::Cancel || event.key == Key::Eof) RuntimePreview::send(RuntimePreview::Action::Close);
                    else if (event.key == Key::Enter) {
                        const auto line = previewInput.text();
                        previewLine->finish("preview> ", previewInput, inputBackend->columns());
                        previewInput.set("");
                        try {
                            const auto words = commandWords(line);
                            if (!words.empty()) {
                                if (words.front() == ".preview") commandsRegistry().dispatch(".preview",
                                    
                                    words);
                                else TerminalConsole::aviso("Preview ativo: use .preview close|reload|reset|status, ou Ctrl+C.");
                            }
                        } catch (const std::exception & error) {
                            TerminalConsole::erro(jls::repl::safeMetadata(error.what()));
                        }
                    }
                    previewLine->draw("preview> ", previewInput, inputBackend->columns());
                }
            }): std::function < void() > {
    });
const auto path = std::filesystem::u8path(caminho);
const ExecutionOptions options {
    true,
    false,
    debugMode
};
ExecutionResult result = manterSessao?executionEngine.executeFileInSession(path, options)
: executionEngine.executeFile(path, options);
if (previewLine) previewLine->finish("preview> ", previewInput, inputBackend->columns());
if (result.success)
return result.exitCode;
if (result.interrupted) {
    TerminalConsole::aviso("Execucao interrompida por Ctrl+C.");
    return 130;
}
JLError::salvarUltimoErro(result.diagnostic, result.source);
if (inputBackend) jls::repl::ReplDiagnosticRenderer::render(result.diagnostic, result.source);
else JLError::renderizar(result.diagnostic, result.source);
if (ConfigManager::carregar().terminal.companion && ConfigManager::carregar().terminal.companionLevel != "quiet" && result.diagnostic.code != JLErrorCode::DEVICE_CONNECTION)
std::cerr << ThemeManager::aplicar(ColorToken::AI,
    "Dica: use 'jls ai error' para explicar este erro.\n");
return result.exitCode;
}

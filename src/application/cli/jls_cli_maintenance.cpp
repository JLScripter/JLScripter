#include "application/cli/jls_cli.hpp"
#include "tooling/package/package.hpp"
#include "application/cli/jls_cli_support.hpp"
#include "application/cli/console.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/exit_codes.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/ai/jlai_engine.hpp"
#include "application/dev/build.hpp"
#include "application/update/updater.hpp"
#include "application/update/update_notifier.hpp"
#include "tooling/build/toolchain_manager.hpp"
#include "jls_version.hpp"
#include "application/cli/repl/terminal_settings_menu.hpp"

#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

using jls::cli::detail::minusculo;

int JlsCli::configCmd(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 1)
        return JlaiEngine::configurar();
    JlsConfig cfg = ConfigManager::carregar();
    using jls::repl::TerminalSettingsSchema;
    if (argumentos[1] == "terminal" || argumentos[1] == "get")
    {
        if(argumentos[1]=="terminal" && ConsoleWin32::stdinInterativo() && ConsoleWin32::stdoutInterativo())
            return jls::repl::terminalSettingsMenu();
        if (argumentos[1] == "get" && argumentos.size() != 3) {
            TerminalConsole::erro("Uso: jls config get terminal.<chave>"); return 2;
        }
        try {
            if (argumentos[1] == "get") std::cout << TerminalSettingsSchema::get(cfg.terminal, argumentos[2]) << '\n';
            else for (const auto& key : TerminalSettingsSchema::keys())
                std::cout << key << "=" << TerminalSettingsSchema::get(cfg.terminal, key) << '\n';
            return 0;
        } catch (const std::exception& error) { TerminalConsole::erro(error.what()); return 2; }
    }
    if (argumentos[1] == "set")
    {
        std::string error;
        if (argumentos.size() != 4 || !TerminalSettingsSchema::set(cfg.terminal, argumentos[2], argumentos[3], &error)) {
            TerminalConsole::erro(error.empty() ? "Uso: jls config set terminal.<chave> <valor>" : error); return 2;
        }
        if (!ConfigManager::salvar(cfg, {argumentos[2]})) {
            TerminalConsole::erro("Nao foi possivel salvar a configuracao."); return 1;
        }
        ConfigManager::aplicar(cfg);
        std::cout << argumentos[2] << "=" << TerminalSettingsSchema::get(cfg.terminal, argumentos[2]) << '\n';
        return 0;
    }
    auto salvar = [&cfg](const std::string &key)
    {
        if (ConfigManager::salvar(cfg, {key})) return true;
        TerminalConsole::erro("Nao foi possivel salvar a configuracao. Nenhuma alteracao foi confirmada.");
        return false;
    };
    if (argumentos.size() >= 3 && argumentos[1] == "theme")
    {
        std::string t = minusculo(argumentos[2]);
        if (t == "dark" || t == "light" || t == "mono")
        {
            cfg.tema = t;
            if (!salvar("tema")) return 1;
            ConfigManager::aplicar(cfg);
            TerminalConsole::sucesso("Tema alterado para: " + t);
            return 0;
        }
        TerminalConsole::erro("Tema invalido. Opcoes: dark, light, mono");
        return 1;
    }
    if (argumentos.size() >= 3 && argumentos[1] == "no-color")
    {
        cfg.noColor = (argumentos[2] == "1" || argumentos[2] == "true");
        if (!salvar("noColor")) return 1;
        ConfigManager::aplicar(cfg);
        TerminalConsole::sucesso(std::string("Modo no-color ") + (cfg.noColor ? "ativado" : "desativado"));
        return 0;
    }
    if (argumentos.size() >= 3 && argumentos[1] == "update-check")
    {
        const std::string value = minusculo(argumentos[2]);
        if (value != "on" && value != "off" && value != "1" && value != "0")
        {
            TerminalConsole::erro("Valor invalido. Use: jls config update-check <on|off>");
            return cliExit(CliExitCode::Usage);
        }
        cfg.updateCheck = value == "on" || value == "1";
        if (!salvar("updateCheck"))
        {
            return cliExit(CliExitCode::Failure);
        }
        TerminalConsole::sucesso(std::string("Verificacao de atualizacoes ") +
                                 (cfg.updateCheck ? "ativada" : "desativada"));
        return 0;
    }
    if (argumentos.size() >= 3 && argumentos[1] == "ai-typing")
    {
        const std::string valor = minusculo(argumentos[2]);
        if (valor != "on" && valor != "off" && valor != "1" && valor != "0")
        {
            TerminalConsole::erro("Valor invalido. Use: jls config ai-typing <on|off>");
            return 1;
        }
        cfg.aiTypingEffect = valor == "on" || valor == "1";
        if (!salvar("aiTypingEffect")) return 1;
        TerminalConsole::sucesso(std::string("Efeito de digitacao ") + (cfg.aiTypingEffect ? "ativado" : "desativado"));
        return 0;
    }
    if (argumentos.size() >= 3 && argumentos[1] == "ai-typing-speed")
    {
        const std::string valor = minusculo(argumentos[2]);
        if (valor != "fast" && valor != "normal" && valor != "slow")
        {
            TerminalConsole::erro("Velocidade invalida. Opcoes: fast, normal, slow");
            return 1;
        }
        cfg.aiTypingSpeed = valor;
        if (!salvar("aiTypingSpeed")) return 1;
        TerminalConsole::sucesso("Velocidade da digitacao alterada para: " + valor);
        return 0;
    }
    if (argumentos.size() >= 3 && (argumentos[1] == "ai-spinner" || argumentos[1] == "ai-emoji"))
    {
        const std::string valor = minusculo(argumentos[2]);
        if (valor != "on" && valor != "off" && valor != "1" && valor != "0")
        {
            TerminalConsole::erro("Valor invalido. Use on ou off.");
            return 1;
        }
        const bool ativo = valor == "on" || valor == "1";
        if (argumentos[1] == "ai-spinner")
            cfg.aiSpinner = ativo;
        else
            cfg.aiEmoji = ativo;
        if (!salvar(argumentos[1] == "ai-spinner" ? "aiSpinner" : "aiEmoji")) return 1;
        TerminalConsole::sucesso(std::string(argumentos[1] == "ai-spinner" ? "Spinner " : "Emojis ") + (ativo ? "ativado" : "desativado"));
        return 0;
    }

    std::cout << ThemeManager::aplicar(ColorToken::Title, "=== Configurações do JLShell ===") << "\n";
    std::cout << "Tema atual     : " << cfg.tema << "\n";
    std::cout << "No-Color       : " << (cfg.noColor ? "sim" : "nao") << "\n";
    std::cout << "Update check   : " << (cfg.updateCheck ? "ativado" : "desativado") << "\n";
    std::cout << "Nome da IA     : " << cfg.aiName << "\n";
    std::cout << "Digitacao IA   : " << (cfg.aiTypingEffect ? "ativada" : "desativada") << "\n";
    std::cout << "Velocidade IA  : " << cfg.aiTypingSpeed << "\n";
    std::cout << "Spinner IA     : " << (cfg.aiSpinner ? "ativado" : "desativado") << "\n";
    std::cout << "Emojis IA      : " << (cfg.aiEmoji ? "ativados" : "desativados") << "\n";
    std::cout << "\nComandos de configuracao:\n";
    std::cout << "  jls config theme <dark|light|mono>\n";
    std::cout << "  jls config no-color <1|0>\n";
    std::cout << "  jls config update-check <on|off>\n";
    std::cout << "  jls config ai-typing <on|off>\n";
    std::cout << "  jls config ai-typing-speed <fast|normal|slow>\n";
    std::cout << "  jls config ai-spinner <on|off>\n";
    std::cout << "  jls config ai-emoji <on|off>\n";
    return 0;
}

int JlsCli::doctor(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() > 2)
    {
        TerminalConsole::erro("Uso: jls doctor [windows|web|android|android-tv]");
        return cliExit(CliExitCode::Usage);
    }
    std::cout << ThemeManager::aplicar(ColorToken::Title, "=== JLShell Doctor ===") << "\n\n";
    TerminalConsole::sucesso("JLShell v" JLS_VERSION " instalado");
    TerminalConsole::info("Diretorio atual: " + fs::current_path().string());
    TerminalConsole::info(std::string("Suporte a Cores: ") + (ThemeManager::isNoColor() ? "Desativado" : "Ativado"));
    TerminalConsole::info(std::string("Status JLS_AI: ") + (JlaiEngine::estaDisponivel() ? "Disponivel" : "Indisponivel"));
    const std::vector<TargetToolchain> targets = argumentos.size() == 2
                                                     ? std::vector<TargetToolchain>{ToolchainManager::inspect(argumentos[1])}
                                                     : ToolchainManager::all();
    bool requestedReady = true;
    for (const auto &target : targets)
    {
        std::cout << "\n"
                  << target.target << " — " << target.status << "\n";
        for (const auto &tool : target.tools)
            std::cout << "  " << (tool.available ? "[OK] " : "[--] ") << tool.name
                      << (tool.available && !tool.path.empty() ? ": " + tool.path : "") << "\n";
        requestedReady = requestedReady && target.ready;
    }
    const auto packageIssues = PackageManager::verifyProject();
    if (packageIssues.empty()) TerminalConsole::sucesso("Pacotes/providers: manifesto, lockfile, hashes e compatibilidade validos; SQLite built-in.");
    for (const auto& issue : packageIssues) TerminalConsole::erro(issue);
    return (!packageIssues.empty() || (argumentos.size() == 2 && !requestedReady)) ? cliExit(CliExitCode::Failure) : 0;
}

int JlsCli::atualizarCli(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() >= 2 && argumentos[1] == "--background")
        return UpdateNotifier::backgroundCheck();
    if (argumentos.size() >= 2 && (argumentos[1] == "--help" || argumentos[1] == "-h" || argumentos[1] == "help"))
    {
        ajudaComando("self-update");
        return 0;
    }
    if (argumentos.size() > 2 ||
        (argumentos.size() == 2 && argumentos[1] != "check" && argumentos[1] != "--check"))
    {
        TerminalConsole::erro("Uso: jls update [check]");
        return cliExit(CliExitCode::Usage);
    }
    const bool somenteChecar = argumentos.size() >= 2 &&
                               (argumentos[1] == "check" || argumentos[1] == "--check");

    TerminalConsole::info("Verificando atualizacoes da JLScript v" JLS_VERSION "...");
    const Updater::AtualizacaoInfo info = Updater::verificar();
    if (info.erro.empty())
        UpdateNotifier::record(info);

    if (!info.erro.empty())
    {
        TerminalConsole::erro("Nao foi possivel verificar atualizacoes: " + info.erro);
        TerminalConsole::info("Verifique manualmente em: " JLS_WEBSITE "/releases/latest");
        return 1;
    }

    if (!info.observacao.empty())
    {
        TerminalConsole::aviso(info.observacao);
        if (!info.disponivel)
            return 0;
    }

    if (!info.disponivel)
    {
        TerminalConsole::sucesso("Voce esta na versao mais recente: JLScript " JLS_VERSION " (build " JLS_BUILD ").");
        return 0;
    }

    std::cout << ThemeManager::aplicar(ColorToken::Success, "\nNova versao disponivel: ") << info.versaoDisponivel
              << " (build " << info.buildDisponivel << "; atual: " JLS_VERSION ", build " JLS_BUILD ")\n\n";

    if (somenteChecar)
    {
        TerminalConsole::info("Use 'jls update' para baixar e instalar a nova versao completa.");
        return 0;
    }

    if (DevBuild::emModoDesenvolvimento())
    {
        TerminalConsole::aviso("Esta e uma copia de desenvolvimento: o jls.exe local se atualiza com 'jls dev build'. "
                               "O 'jls update' atualiza instalacoes completas distribuidas.");
        return 0;
    }

    return Updater::baixarEInstalar(info) ? 0 : 1;
}

int JlsCli::devCmd(const std::vector<std::string> &argumentos)
{
    const std::string sub = argumentos.size() >= 2 ? argumentos[1] : "build";

    if (sub == "help" || sub == "--help" || sub == "-h")
    {
        ajudaDev();
        return 0;
    }
    if (sub == "status" || sub == "--status")
        return DevBuild::status();

    if (sub == "watch" || sub == "--watch" || sub == "-w")
    {
        if (!DevBuild::emModoDesenvolvimento())
        {
            TerminalConsole::erro("jls dev watch so funciona na pasta de desenvolvimento (com CMakeLists.txt e src/).");
            return 1;
        }
        return DevBuild::assistir(argumentos);
    }

    const bool limpo = (sub == "clean" || sub == "--clean" || sub == "-c");
    if (sub == "build" || sub == "--build" || limpo)
    {
        if (!DevBuild::emModoDesenvolvimento())
        {
            TerminalConsole::erro("jls dev so funciona na pasta de desenvolvimento (com CMakeLists.txt e src/).");
            TerminalConsole::info("Para atualizar uma instalacao completa, use: jls update");
            return 1;
        }
        if (!DevBuild::construir(limpo))
            return 1;
        if (DevBuild::sincronizarExecutavel())
        {
            DevBuild::trocarExecutavel(limpo
                                           ? "jls.exe reconstruido do zero a partir de src/."
                                           : "jls.exe atualizado com o codigo atual de src/.");
            return 0;
        }
        TerminalConsole::info("jls.exe ja corresponde exatamente ao codigo atual de src/.");
        return 0;
    }

    TerminalConsole::erro("Subcomando dev desconhecido: " + sub + ". Use 'jls dev help'.");
    return 1;
}

int JlsCli::desinstalar(const std::vector<std::string> &argumentos) const
{
    (void)argumentos;
    TerminalConsole::aviso("Desinstalacao do JLShell solicitada.");
    return 0;
}

int JlsCli::indisponivel(const std::string &comando, const std::string &detalhe)
{
    TerminalConsole::aviso("jls " + comando + ": " + detalhe);
    return 1;
}

#include "jls_cli.hpp"

#include "terminal.hpp"
#include "console.hpp"
#include "config_manager.hpp"
#include "argument_parser.hpp"
#include "command_router.hpp"
#include "exit_codes.hpp"
#include "theme/theme_manager.hpp"
#include "../ai/jlai_engine.hpp"
#include "../ai/jlai_locator.hpp"
#include "../ai/jlai_renderer.hpp"
#include "../package/manifest.hpp"
#include "../compiler/compiler.hpp"
#include "../compiler/bytecode_compiler.hpp"
#include "../language/language_kit.hpp"
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"
#include "../dev/build.hpp"
#include "../update/updater.hpp"
#include "../update/update_notifier.hpp"
#include "../std/test/test_module.hpp"
#include "../std/cli/cli_module.hpp"
#include "../std/ui/ui_device.hpp"
#include "../build/project_manifest.hpp"
#include "../build/toolchain_manager.hpp"
#include "../build/build_manager.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#endif

#include "jls_version.hpp"

namespace fs = std::filesystem;

namespace
{
    bool jlaiEmIngles()
    {
        return ConfigManager::carregar().aiLanguage == "en-US";
    }

    const char *textoJlai(const char *portugues, const char *ingles)
    {
        return jlaiEmIngles() ? ingles : portugues;
    }

    bool utf8Valido(const std::string &texto)
    {
        const auto continuacao = [](unsigned char byte)
        {
            return byte >= 0x80 && byte <= 0xBF;
        };

        for (size_t i = 0; i < texto.size();)
        {
            const unsigned char primeiro = static_cast<unsigned char>(texto[i]);
            if (primeiro <= 0x7F)
            {
                ++i;
                continue;
            }
            if (primeiro >= 0xC2 && primeiro <= 0xDF)
            {
                if (i + 1 >= texto.size() ||
                    !continuacao(static_cast<unsigned char>(texto[i + 1])))
                    return false;
                i += 2;
                continue;
            }
            if (primeiro >= 0xE0 && primeiro <= 0xEF)
            {
                if (i + 2 >= texto.size())
                    return false;
                const unsigned char segundo = static_cast<unsigned char>(texto[i + 1]);
                const unsigned char terceiro = static_cast<unsigned char>(texto[i + 2]);
                const bool segundoValido =
                    (primeiro == 0xE0 && segundo >= 0xA0 && segundo <= 0xBF) ||
                    (primeiro == 0xED && segundo >= 0x80 && segundo <= 0x9F) ||
                    ((primeiro >= 0xE1 && primeiro <= 0xEC) && continuacao(segundo)) ||
                    ((primeiro >= 0xEE && primeiro <= 0xEF) && continuacao(segundo));
                if (!segundoValido || !continuacao(terceiro))
                    return false;
                i += 3;
                continue;
            }
            if (primeiro >= 0xF0 && primeiro <= 0xF4)
            {
                if (i + 3 >= texto.size())
                    return false;
                const unsigned char segundo = static_cast<unsigned char>(texto[i + 1]);
                const bool segundoValido =
                    (primeiro == 0xF0 && segundo >= 0x90 && segundo <= 0xBF) ||
                    (primeiro == 0xF4 && segundo >= 0x80 && segundo <= 0x8F) ||
                    ((primeiro >= 0xF1 && primeiro <= 0xF3) && continuacao(segundo));
                if (!segundoValido ||
                    !continuacao(static_cast<unsigned char>(texto[i + 2])) ||
                    !continuacao(static_cast<unsigned char>(texto[i + 3])))
                    return false;
                i += 4;
                continue;
            }
            return false;
        }
        return true;
    }

    bool decodificarBase64(const std::string &entrada, std::string &saida)
    {
        static const std::string alfabeto =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        saida.clear();
        if (entrada.empty() || entrada.size() % 4 != 0)
            return false;

        for (size_t i = 0; i < entrada.size(); i += 4)
        {
            const bool ultimoBloco = i + 4 == entrada.size();
            const char c0 = entrada[i];
            const char c1 = entrada[i + 1];
            const char c2 = entrada[i + 2];
            const char c3 = entrada[i + 3];
            if (c0 == '=' || c1 == '=')
                return false;
            if ((c2 == '=' || c3 == '=') && !ultimoBloco)
                return false;
            if (c2 == '=' && c3 != '=')
                return false;

            const size_t v0 = alfabeto.find(c0);
            const size_t v1 = alfabeto.find(c1);
            const size_t v2 = c2 == '=' ? 0 : alfabeto.find(c2);
            const size_t v3 = c3 == '=' ? 0 : alfabeto.find(c3);
            if (v0 == std::string::npos || v1 == std::string::npos ||
                v2 == std::string::npos || v3 == std::string::npos)
                return false;

            const unsigned int bloco =
                (static_cast<unsigned int>(v0) << 18) |
                (static_cast<unsigned int>(v1) << 12) |
                (static_cast<unsigned int>(v2) << 6) |
                static_cast<unsigned int>(v3);
            saida.push_back(static_cast<char>((bloco >> 16) & 0xFF));
            if (c2 != '=')
                saida.push_back(static_cast<char>((bloco >> 8) & 0xFF));
            if (c3 != '=')
                saida.push_back(static_cast<char>(bloco & 0xFF));
        }

        return !saida.empty() && utf8Valido(saida) &&
               saida.find_first_not_of(" \t\r\n") != std::string::npos;
    }

    std::string minusculo(std::string texto)
    {
        for (char &c : texto)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return texto;
    }

void escrever(const fs::path &arquivo, const std::string &conteudo)
    {
        std::ofstream saida(arquivo, std::ios::binary);
        if (!saida)
            throw std::runtime_error("Nao foi possivel criar: " + arquivo.string());
    saida << conteudo;
}

std::vector<fs::path> coletarArquivosJls(const fs::path& input)
{
    std::error_code error;
    fs::path path = fs::absolute(input, error);
    if (!error) path = fs::weakly_canonical(path, error);
    if (error || !fs::exists(path)) throw std::runtime_error("Caminho nao encontrado: " + input.u8string());
    if (fs::is_regular_file(path))
    {
        if (path.extension() != ".jls") throw std::runtime_error("Esperado arquivo .jls: " + path.u8string());
        return {path};
    }
    if (!fs::is_directory(path)) throw std::runtime_error("Caminho nao e arquivo nem diretorio: " + path.u8string());

    std::vector<fs::path> files;
    fs::recursive_directory_iterator iterator(path, fs::directory_options::skip_permission_denied, error), end;
    while (!error && iterator != end)
    {
        const fs::directory_entry& entry = *iterator;
        const std::string name = entry.path().filename().u8string();
        if (entry.is_directory(error) &&
            (name == ".git" || name == "build" || name == "node_modules" || name == ".jls-cache"))
        {
            iterator.disable_recursion_pending();
        }
        else if (entry.is_regular_file(error) && entry.path().extension() == ".jls")
        {
            files.push_back(entry.path());
        }
        iterator.increment(error);
    }
    if (error) throw std::runtime_error("Falha ao percorrer diretorio: " + error.message());
    std::sort(files.begin(), files.end());
    return files;
}

std::string lerArquivoTexto(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Nao foi possivel ler: " + path.u8string());
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

std::string formatarFonte(const std::string& source)
{
    std::string result;
    std::size_t start = 0;
    while (start < source.size())
    {
        const std::size_t newline = source.find('\n', start);
        const bool hasNewline = newline != std::string::npos;
        std::size_t end = hasNewline ? newline : source.size();
        const bool crlf = end > start && source[end - 1] == '\r';
        if (crlf) --end;
        while (end > start && (source[end - 1] == ' ' || source[end - 1] == '\t')) --end;
        result.append(source, start, end - start);
        if (hasNewline) result += crlf ? "\r\n" : "\n";
        start = hasNewline ? newline + 1 : source.size();
    }
    return result;
}

void escreverAtomico(const fs::path& path, const std::string& content)
{
    const fs::path temporary = path.parent_path() / (path.filename().u8string() + ".jlsfmt.tmp");
    escrever(temporary, content);
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw std::runtime_error("Nao foi possivel substituir: " + path.u8string());
    }
#else
    std::error_code error;
    fs::rename(temporary, path, error);
    if (error) throw std::runtime_error("Nao foi possivel substituir: " + path.u8string());
#endif
}

    void atualizarConhecimentoJlai()
    {
        const fs::path script = JlaiLocator::encontrarScript();
        if (script.empty())
            return;
        std::string pythonExec = JlaiLocator::encontrarPython();
        if (pythonExec.empty())
            pythonExec = "python";
        const std::string comando = pythonExec + " \"" + script.string() + "\" update";
        const int resultado = std::system(comando.c_str());
        if (resultado != 0)
            std::cerr << ThemeManager::aplicar(ColorToken::Warning, "[aviso] A base da JLS_AI nao foi atualizada automaticamente. Use: jls ai update\n");
    }

    std::string apararSaida(std::string texto)
    {
        const size_t inicio = texto.find_first_not_of(" \t\r\n");
        if (inicio == std::string::npos)
            return "";
        const size_t fim = texto.find_last_not_of(" \t\r\n");
        return texto.substr(inicio, fim - inicio + 1);
    }

    bool contemDiagnosticoJls(const std::string &texto)
    {
        for (size_t i = 0; i + 4 < texto.size(); ++i)
        {
            if (texto[i] == 'J' && texto[i + 1] == 'L' &&
                std::isdigit(static_cast<unsigned char>(texto[i + 2])) &&
                std::isdigit(static_cast<unsigned char>(texto[i + 3])) &&
                std::isdigit(static_cast<unsigned char>(texto[i + 4])))
                return true;
        }
        return false;
    }

    void imprimirSaidaAssistida(const std::string &saida)
    {
        std::istringstream linhas(saida);
        std::string linha;
        bool primeira = true;
        while (std::getline(linhas, linha))
        {
            std::cout << (primeira ? "Saída: >> " : "       >> ") << linha << "\n";
            primeira = false;
        }
        if (primeira)
            std::cout << "Saída: >> (sem saída)\n";
    }

    bool executarArquivoComJlai(const std::string &nomeArquivo, bool debug)
    {
        std::error_code erro;
        fs::path arquivo = fs::absolute(fs::path(nomeArquivo), erro);
        if (erro || arquivo.extension() != ".jls" || !fs::is_regular_file(arquivo))
        {
            TerminalConsole::erro("Arquivo JLScript nao encontrado: " + nomeArquivo);
            return false;
        }

        arquivo = fs::weakly_canonical(arquivo, erro);
        const std::string caminho = (erro ? fs::path(nomeArquivo) : arquivo).generic_string();
        JlaiResponse aberta = JlaiEngine::consultar(".open \"" + caminho + "\"", "", debug);
        if (!aberta.sucesso || !aberta.comandoSucesso)
        {
            TerminalConsole::erro(aberta.resposta.empty() ? aberta.erroDetalhe : aberta.resposta);
            return false;
        }

        std::cout << "\n[ JLS AI ]\n\nExecutando " << arquivo.filename().string() << "...\n\n";
        JlaiResponse execucao = JlaiEngine::consultar(".run", "", debug);
        const std::string saida = apararSaida(execucao.resposta);
        const bool falhou = !execucao.sucesso || !execucao.comandoSucesso || contemDiagnosticoJls(saida);

        if (!falhou)
        {
            std::cout << "Parabéns! \xF0\x9F\x8E\x89\n\n"
                      << "Não deu nenhum erro.\n\n";
            imprimirSaidaAssistida(saida);
            std::cout << "\n";
            return true;
        }

        std::cout << "Encontrei um erro durante a execução.\n\n";
        imprimirSaidaAssistida(saida.empty() ? execucao.erroDetalhe : saida);
        std::cout << "\n";

        const JlsConfig config = ConfigManager::carregar();
        if (config.aiAgentEnabled && config.aiDiagnosticsEnabled)
        {
            const std::string contexto = saida.empty() ? execucao.erroDetalhe : saida;
            JlaiResponse explicacao = JlaiRenderer::consultar(
                "Explique de forma curta o erro desta execucao JLScript e mostre como corrigir.",
                contexto,
                debug);
            if (explicacao.sucesso)
                JlaiRenderer::imprimirResposta(explicacao);
            else
                TerminalConsole::aviso(explicacao.erroDetalhe);
        }
        return false;
    }
}

JlsCli::JlsCli()
{
    JlsConfig cfg = ConfigManager::carregar();
    ConfigManager::aplicar(cfg);
}

JlsCli::JlsCli(Terminal &terminal) : terminalInstance(&terminal)
{
    JlsConfig cfg = ConfigManager::carregar();
    ConfigManager::aplicar(cfg);
}

JlsCli::~JlsCli() = default;

Terminal& JlsCli::terminal()
{
    if (!terminalInstance)
    {
        ownedTerminal = std::make_unique<Terminal>();
        terminalInstance = ownedTerminal.get();
    }
    return *terminalInstance;
}

int JlsCli::run(int argc, char* argv[])
{
    if (argc == 1)
    {
        std::error_code error;
        const fs::path executable = fs::absolute(fs::u8path(argv[0]), error);
        const fs::path sidecar = executable.parent_path() / "jls.app";
        if (!error && fs::is_regular_file(sidecar, error))
        {
            std::ifstream input(sidecar);
            std::string line;
            while (std::getline(input, line))
                if (line.rfind("entry=", 0) == 0)
                    return executar({"run", (executable.parent_path() / fs::u8path(line.substr(6))).u8string()});
            throw std::runtime_error("BuildPackageError: jls.app não define entry.");
        }
    }
    return executar(ConsoleWin32::argumentosUtf8(argc, argv));
}

CommandRouter JlsCli::criarRoteador()
{
    CommandRouter router;
    router.add({"run", {}, "Executa um arquivo JLScript", [this](const auto& args) { return executarProjeto(args); }});
    router.add({"preview", {}, "Abre o JLScript Device Preview", [this](const auto& args) { return visualizarProjeto(args); }});
    router.add({"targets", {}, "Lista targets de build", [this](const auto& args) { return listarTargets(args); }});
    router.add({"clean", {}, "Remove intermediários de build", [this](const auto& args) { return limparBuild(args); }});
    router.add({"build", {}, "Compila para executavel nativo", [this](const auto& args) { return compilarProjeto(args); }});
    router.add({"compile", {}, "Gera bytecode JLScript", [this](const auto& args) { return compilarBytecode(args); }});
    router.add({"verify-bytecode", {}, "Valida bytecode JLScript", [this](const auto& args) { return verificarBytecode(args); }});
    router.add({"test", {}, "Executa testes do projeto", [this](const auto& args) { return testar(args); }});
    router.add({"fmt", {}, "Formata codigo JLScript", [this](const auto& args) { return formatar(args); }});
    router.add({"lint", {}, "Analisa codigo JLScript", [this](const auto& args) { return analisar(args); }});
    router.add({"update", {}, "Verifica e instala atualizacoes", [this](const auto& args) { return atualizarCli(args); }});
    router.add({"repl", {}, "Abre o terminal interativo", [this](const auto&) { terminal().iniciar(); return 0; }});
    router.add({"config", {}, "Configura a CLI", [this](const auto& args) { return configCmd(args); }});
    router.add({"new", {}, "Cria um projeto", [this](const auto& args) { return novo(args); }});
    router.add({"create", {}, "Cria projeto ou aplicativo", [this](const auto& args) { return novo(args); }});
    router.add({"init", {}, "Inicializa um projeto", [this](const auto& args) { return iniciarProjeto(args); }});
    router.add({"fix", {}, "Aplica correcoes seguras", [this](const auto& args) { return corrigir(args); }});
    router.add({"ai", {}, "Abre ou consulta a JLS AI", [this](const auto& args) { return ia(args); }});
    router.add({"doctor", {}, "Verifica o ambiente", [this](const auto& args) { return doctor(args); }});
    router.add({"dev", {}, "Ferramentas do checkout de desenvolvimento", [this](const auto& args) { return devCmd(args); }});
    router.add({"language", {"linguagem"}, "Cria e executa linguagens do #compiler", [this](const auto& args) { return languageCmd(args); }});
    router.add({"selfhost", {}, "Ferramentas de self-hosting da JLScript", [this](const auto& args) { return selfhostCmd(args); }});
    return router;
}

int JlsCli::executar(const std::vector<std::string> &argsInput)
{
    std::vector<std::string> argumentos = argsInput;
    while (!argumentos.empty())
    {
        if (argumentos.front() == "--no-color")
        {
            ThemeManager::setNoColor(true);
            argumentos.erase(argumentos.begin());
        }
        else if (argumentos.front() == "--verbose")
        {
            verbose = true;
            argumentos.erase(argumentos.begin());
        }
        else break;
    }

    if (argumentos.empty())
    {
        UpdateNotifier::afterCommand();
        terminal().iniciar();
        return 0;
    }

    const std::string &comando = argumentos[0];
    if (argumentos.size() == 2 && argumentos[1] == "update")
        return atualizarPacote(comando);
    if (argumentos.size() == 2 && argumentos[1] == "publish")
        return publicarPacote(comando);
    if (argumentos.size() == 2 && argumentos[1] == "--version")
    {
        const fs::path fonte = localizarPacote(comando);
        if (fonte.empty())
        {
            TerminalConsole::erro("Pacote nao encontrado: " + comando);
            return 1;
        }
        try
        {
            const PackageInfo pacote = PackageManifest::lerFonte(fonte);
            std::cout << "Nome: " << pacote.nome << "\n";
            std::cout << "Versao: " << pacote.versao << "\n";
            std::cout << "Autor: " << pacote.autor << "\n";
            std::cout << "Descricao: " << pacote.descricao << "\n";
            return 0;
        }
        catch (const std::exception &erro)
        {
            TerminalConsole::erro(std::string("Nao foi possivel ler a versao do pacote: ") + erro.what());
            return 1;
        }
    }
    if (comando == "--version" || comando == "-v" || comando == "version")
    {
        std::cout << "JLScript " JLS_VERSION "\n";
        if (verbose)
            std::cerr << "[verbose] build: " JLS_BUILD << " (" JLS_BUILD_TYPE ")\n"
                      << "[verbose] arch: " JLS_ARCH "\n";
        return 0;
    }
    if (comando == "--help" || comando == "-h" || comando == "help")
    {
        ajuda();
        return 0;
    }
    if (fs::u8path(comando).extension() == ".jls")
    {
        std::vector<std::string> direct{"run"};
        direct.insert(direct.end(), argumentos.begin(), argumentos.end());
        const int result = executarProjeto(direct);
        UpdateNotifier::afterCommand();
        return result;
    }
    if (fs::u8path(comando).extension() == ".jlb")
    {
        TerminalConsole::erro("A execucao de bytecode .jlb ainda nao esta disponivel. Use 'jls verify-bytecode'.");
        return cliExit(CliExitCode::Usage);
    }

    CommandRouter router = criarRoteador();
    if (router.contains(comando))
    {
        try
        {
            const int result = router.dispatch(comando, argumentos);
            if (comando != "update") UpdateNotifier::afterCommand();
            return result;
        }
        catch (const std::exception& error)
        {
            TerminalConsole::erro(error.what());
            return cliExit(CliExitCode::Failure);
        }
    }

    std::string message = "Comando desconhecido: " + comando;
    const std::string suggestion = router.suggestion(comando);
    if (!suggestion.empty()) message += "\n\nVoce quis dizer:\n  " + suggestion;
    message += "\n\nUse:\n  jls --help";
    TerminalConsole::erro(message);
    return cliExit(CliExitCode::Usage);
}

int JlsCli::configCmd(const std::vector<std::string> &argumentos)
{
    JlsConfig cfg = ConfigManager::carregar();
    if (argumentos.size() >= 3 && argumentos[1] == "theme")
    {
        std::string t = minusculo(argumentos[2]);
        if (t == "dark" || t == "light" || t == "mono")
        {
            cfg.tema = t;
            ConfigManager::salvar(cfg);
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
        ConfigManager::salvar(cfg);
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
        if (!ConfigManager::salvar(cfg))
        {
            TerminalConsole::erro("Nao foi possivel salvar a configuracao.");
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
        ConfigManager::salvar(cfg);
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
        ConfigManager::salvar(cfg);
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
        ConfigManager::salvar(cfg);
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

int JlsCli::novo(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 2)
        return criarProjeto("projeto", argumentos[1]) ? 0 : 1;
    if (argumentos.size() == 3 && (argumentos[1] == "pacote" || argumentos[1] == "folder"))
        return criarProjeto(argumentos[1] == "folder" ? "pacote" : argumentos[1], argumentos[2]) ? 0 : 1;
    if (argumentos.size() == 3 && (argumentos[1] == "app" || argumentos[1] == "aplicativo"))
        return criarProjeto("app", argumentos[2]) ? 0 : 1;

    TerminalConsole::erro("Uso: jls new <nome> | jls create app <nome> | jls new pacote <nome>");
    return 1;
}

bool JlsCli::criarProjeto(const std::string &tipo, const std::string &nome) const
{
    if (nome.empty() || nome.find_first_of("\\/:*?\"<>|") != std::string::npos)
    {
        TerminalConsole::erro("Nome de projeto invalido.");
        return false;
    }

    fs::path diretorio = fs::current_path() / nome;
    if (fs::exists(diretorio))
    {
        TerminalConsole::erro("A pasta '" + nome + "' ja existe.");
        return false;
    }

    fs::create_directories(diretorio);
    const std::string arquivo = minusculo(nome) + ".jls";
    std::string principal;
    if (tipo == "pacote")
    {
        principal = "// Código principal do pacote " + nome + "\n";
        escrever(diretorio / arquivo, principal);
        escrever(diretorio / "jls.json",
                 "{\n"
                 "  \"nome\": \"" +
                     nome + "\",\n"
                            "  \"versao\": \"" JLS_VERSION "\",\n"
                            "  \"autor\": \"\",\n"
                            "  \"descricao\": \"\",\n"
                            "  \"principal\": \"" +
                     arquivo + "\"\n"
                               "}\n");
    }
    else if (tipo == "app")
    {
        fs::create_directories(diretorio / "assets");
        principal = "import [#ui, #style]\n\n"
                    "va app = ui.janela()\n"
                    "app.nome(\"" + nome + "\")\n"
                    "app.dispositivo(\"desktop\")\n"
                    "app.ui({\n    main(class=\"app\") {\n        h1(\"" + nome + "\")\n        btn { text = \"Começar\" }\n    }\n})\n"
                    "app.style({ width: 100vw, height: 100vh, background(\"#101010\"), color(\"#ffffff\"), padding: 24px })\n"
                    "app.abrir()\n";
        escrever(diretorio / "app.jls", principal);
        JlsProjectManifest manifest;
        manifest.name = nome; manifest.entry = "app.jls"; manifest.device = "desktop";
        manifest.target = "windows"; manifest.orientation = "landscape";
        ProjectManifest::save(diretorio / "jls.project", manifest);
    }
    else
    {
        principal = "mostrar(\"Ola, " + nome + "!\")\n";
        escrever(diretorio / "app.jls", principal);
    }

    escrever(diretorio / "README.md", "# " + nome + "\n\nProjeto criado com JLShell v" JLS_VERSION "\n");
    escrever(diretorio / "LICENSE", "MIT License\n");
    escrever(diretorio / ".gitignore", "build/\ndist/\n.jls/\n.jls-cache/\n*.exe\n");

    TerminalConsole::sucesso("Projeto criado em " + diretorio.string());
    return true;
}

fs::path JlsCli::localizarPacote(const std::string &nome) const
{
    const fs::path pasta = fs::current_path() / nome;
    const fs::path direto = pasta / (minusculo(nome) + ".jls");
    if (fs::exists(direto))
        return direto;
    const fs::path legada = pasta / (nome + ".jls");
    if (fs::exists(legada))
        return legada;
    const fs::path atual = fs::current_path() / (minusculo(nome) + ".jls");
    if (fs::exists(atual))
        return atual;
    return {};
}

int JlsCli::atualizarPacote(const std::string &nome)
{
    try
    {
        const fs::path fonte = localizarPacote(nome);
        if (fonte.empty())
        {
            TerminalConsole::erro("Pacote nao encontrado: " + nome);
            return 1;
        }
        PackageInfo pacote = PackageManifest::lerFonte(fonte);
        PackageManifest::salvarPacote(fonte.parent_path(), pacote);
        TerminalConsole::sucesso("pacote.json atualizado em " + (fonte.parent_path() / "pacote.json").string());
        atualizarConhecimentoJlai();
        return 0;
    }
    catch (const std::exception &erro)
    {
        TerminalConsole::erro(std::string("Nao foi possivel atualizar o pacote: ") + erro.what());
        return 1;
    }
}

int JlsCli::publicarPacote(const std::string &nome)
{
    const fs::path fonte = localizarPacote(nome);
    if (fonte.empty())
    {
        TerminalConsole::erro("Pacote nao encontrado: " + nome);
        return 1;
    }
    if (atualizarPacote(nome) != 0)
        return 1;
    if (analisar({"lint", fonte.string()}) != 0)
        return 1;
    try
    {
        BytecodeCompiler compilador;
        compilador.compilarArquivo(fonte.string(), (fonte.parent_path() / "build" / (fonte.stem().string() + ".jlb")).string());
    }
    catch (const std::exception &erro)
    {
        TerminalConsole::erro(std::string("Compilacao do pacote falhou: ") + erro.what());
        return 1;
    }

    TerminalConsole::sucesso("Pacote validado e compilado em build/");
    return 0;
}

int JlsCli::executarProjeto(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"time", '\0', false}}, true);
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls run --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help")) { ajudaComando("run"); return 0; }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Arquivo nao informado.\n\nUso:\n  jls run <arquivo.jls> [-- argumentos]\n\nUse:\n  jls run --help");
        return cliExit(CliExitCode::Usage);
    }

    const fs::path path = fs::u8path(parsed.positionals.front());
    if (path.extension() != ".jls")
    {
        TerminalConsole::erro("jls run aceita somente .jls. Bytecode pode ser validado com 'jls verify-bytecode'.");
        return cliExit(CliExitCode::Usage);
    }
    CliModule::definirArgumentos(parsed.programArguments);
    const auto start = std::chrono::steady_clock::now();
    if (verbose)
    {
        std::error_code error;
        const fs::path resolved = fs::absolute(path, error);
        std::cerr << "[verbose] arquivo: " << (error ? path.u8string() : resolved.u8string()) << "\n"
                  << "[verbose] argumentos do programa: " << parsed.programArguments.size() << "\n";
    }
    const int exitCode = terminal().executarArquivo(path.u8string());
    if (parsed.has("time"))
    {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        std::cerr << "Tempo: " << elapsed << " ms\n";
    }
    return exitCode;
}

int JlsCli::visualizarProjeto(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"device", '\0', true}, {"dispositivo", '\0', true},
               {"platform", '\0', true}, {"sistema", '\0', true},
               {"orientation", '\0', true}, {"orientacao", '\0', true},
               {"width", '\0', true}, {"largura", '\0', true},
               {"height", '\0', true}, {"altura", '\0', true}, {"watch", 'w', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse: jls preview --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        std::cout << "jls preview\n\nUso:\n  jls preview [app.jls] [--device mobile] [--platform android]\n"
                     "              [--orientation portrait] [--width 390] [--height 844]\n\n"
                     "Abre um Device Preview; não é emulador Android/iOS.\n";
        return 0;
    }
    if (parsed.has("watch"))
    {
        TerminalConsole::erro("PreviewWatchUnavailable: --watch ainda não preserva/recria a janela com segurança. Use jls preview novamente após alterar o arquivo.");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.positionals.size() > 1)
    {
        TerminalConsole::erro("Uso: jls preview [app.jls] [opções]");
        return cliExit(CliExitCode::Usage);
    }
    try
    {
        const auto manifest = ProjectManifest::find();
        const fs::path entry = ProjectManifest::resolveEntry(manifest,
            parsed.positionals.empty() ? std::string{} : parsed.positionals.front());
        if (!fs::is_regular_file(entry)) throw std::runtime_error("Arquivo não encontrado: " + entry.u8string());
        UIPreviewOverride override; override.enabled = true;
        const auto option = [&](const std::string &en, const std::string &pt) {
            return parsed.has(en) ? parsed.value(en) : parsed.value(pt);
        };
        std::string device = option("device", "dispositivo");
        std::string platform = option("platform", "sistema");
        std::string orientation = option("orientation", "orientacao");
        if (device.empty() && manifest) device = manifest->device;
        if (orientation.empty() && manifest) orientation = manifest->orientation;
        if (!device.empty()) override.device = UIDevices::parseDevice(device);
        if (!platform.empty()) override.platform = UIDevices::parsePlatform(platform);
        if (!orientation.empty()) override.orientation = UIDevices::parseOrientation(orientation);
        const std::string width = option("width", "largura"), height = option("height", "altura");
        if (!width.empty()) override.width = std::stoi(width); else if (manifest && manifest->width) override.width = manifest->width;
        if (!height.empty()) override.height = std::stoi(height); else if (manifest && manifest->height) override.height = manifest->height;
        UIDevices::setPreviewOverride(override);
        const int result = terminal().executarArquivo(entry.u8string());
        UIDevices::clearPreviewOverride();
        return result;
    }
    catch (...)
    {
        UIDevices::clearPreviewOverride();
        throw;
    }
}

int JlsCli::listarTargets(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() > 1 && argumentos[1] != "--help" && argumentos[1] != "-h")
    {
        TerminalConsole::erro("Uso: jls targets");
        return cliExit(CliExitCode::Usage);
    }
    std::cout << "Available JLScript targets\n\n";
    for (const auto &target : ToolchainManager::all())
        std::cout << target.target << "\t" << target.status << "\n";
    return 0;
}

int JlsCli::compilarProjeto(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"release", '\0', false}, {"debug", '\0', false},
               {"output", 'o', true}, {"target", 't', true}, {"verbose", '\0', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls build --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help")) { ajudaComando("build"); return 0; }
    if (parsed.has("release") && parsed.has("debug"))
    {
        TerminalConsole::erro("Use apenas um modo de build: --release ou --debug.");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.positionals.size() > 1)
    {
        TerminalConsole::erro("Uso: jls build [arquivo.jls] [--target windows] [--release|--debug]");
        return cliExit(CliExitCode::Usage);
    }
    const std::string explicitEntry = parsed.positionals.empty() ? std::string{} : parsed.positionals.front();
    const auto manifest = ProjectManifest::find(explicitEntry.empty() ? fs::current_path() : fs::u8path(explicitEntry));
    const std::string target = parsed.has("target") ? parsed.value("target") : (manifest ? manifest->target : std::string{});
    if (!target.empty())
    {
        if (parsed.has("output"))
        {
            TerminalConsole::erro("--output pertence ao compilador nativo legado; builds por target usam dist/<target>/.");
            return cliExit(CliExitCode::Usage);
        }
        const fs::path entry = ProjectManifest::resolveEntry(manifest, explicitEntry);
        std::cout << "[ JLScript Build ]\n\nApp: "
                  << (manifest ? manifest->name : entry.stem().u8string())
                  << "\nTarget: " << target
                  << "\nMode: " << (parsed.has("debug") ? "Debug" : "Release") << "\n\n";
        const BuildResult result = BuildManager::build({entry, target,
            parsed.has("debug") ? BuildMode::Debug : BuildMode::Release,
            manifest, parsed.has("verbose") || verbose});
        TerminalConsole::sucesso("Build concluído.");
        std::cout << "\nOutput:\n" << result.artifact.u8string() << "\n";
        return 0;
    }
    if (explicitEntry.empty())
    {
        TerminalConsole::erro("Arquivo não informado e nenhum target foi definido em jls.project.");
        return cliExit(CliExitCode::Usage);
    }
    Compiler compilador;
    const fs::path output = compilador.compilarArquivo(
        explicitEntry, parsed.value("output"), !parsed.has("debug"));
    TerminalConsole::sucesso("Compilacao concluida");
    std::cout << "  " << output.u8string() << "\n";
    return 0;
}

int JlsCli::limparBuild(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(tail, {{"all", '\0', false}, {"help", 'h', false}});
    if (!parsed.valid || !parsed.positionals.empty())
    {
        TerminalConsole::erro(parsed.valid ? "Uso: jls clean [--all]" : parsed.error);
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help")) { std::cout << "jls clean\n\nRemove build/ e .jls/build-cache/. --all também remove dist/.\n"; return 0; }
    const auto manifest = ProjectManifest::find();
    BuildManager::clean(manifest ? manifest->root : fs::current_path(), parsed.has("all"));
    TerminalConsole::sucesso(parsed.has("all") ? "Intermediários e artefatos removidos." : "Intermediários removidos.");
    return 0;
}

int JlsCli::compilarBytecode(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"output", 'o', true}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls compile --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help"))
    {
        std::cout << "jls compile\n\nUso:\n  jls compile <arquivo.jls> [-o <arquivo.jlb>]\n";
        return 0;
    }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Uso: jls compile <arquivo.jls> [-o <arquivo.jlb>]");
        return cliExit(CliExitCode::Usage);
    }
    const std::string arquivo = parsed.positionals.front();
    if (!fs::is_regular_file(fs::u8path(arquivo)))
    {
        TerminalConsole::erro("Arquivo nao encontrado: " + arquivo);
        return cliExit(CliExitCode::Failure);
    }
    BytecodeCompiler compilador;
    compilador.compilarArquivo(arquivo, parsed.value("output"));
    TerminalConsole::sucesso("Bytecode gerado em build/");
    return cliExit(CliExitCode::Success);
}

int JlsCli::verificarBytecode(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 2 && (argumentos[1] == "--help" || argumentos[1] == "-h"))
    {
        std::cout << "jls verify-bytecode\n\nUso:\n  jls verify-bytecode <arquivo.jlb>\n";
        return 0;
    }
    if (argumentos.size() != 2)
    {
        TerminalConsole::erro("Uso: jls verify-bytecode <arquivo.jlb>");
        return 2;
    }
    try
    {
        BytecodeCompiler::validarArquivo(argumentos[1]);
        TerminalConsole::sucesso("Bytecode JLSB valido: " + argumentos[1]);
        return 0;
    }
    catch (const std::exception &erro)
    {
        TerminalConsole::erro(erro.what());
        return 1;
    }
}

int JlsCli::ia(const std::vector<std::string> &argumentos)
{
    const bool modoDebug = argumentos.size() >= 2 && argumentos[1] == "--debug";
    const bool execucaoInicial = argumentos.size() == 3 &&
                                 (argumentos[1] == "--run" || argumentos[1] == "run");
    if (argumentos.size() == 2 && !modoDebug)
    {
        const std::string &arg = argumentos[1];
        if (arg == "--help" || arg == "help" || arg == "-h")
        {
            std::cout << "JLS_AI\n\n"
                      << "Uso:\n"
                      << "  jls ai\n"
                      << "  jls ai <pergunta>\n"
                      << "  jls ai --run <arquivo.jls>\n"
                      << "  jls ai --debug <pergunta>\n"
                      << "  jls ai ask-b64 <pergunta-base64>\n\n"
                      << "Comandos:\n"
                      << "  --help       Mostra esta ajuda\n"
                      << "  --version    Mostra a versão da JLS_AI\n"
                      << "  --status     Mostra o status da JLS_AI\n"
                      << "  --erro       Mostra o último erro do JLScript\n";
            return 0;
        }

        if (arg == "--version" || arg == "version" || arg == "-v")
        {
            std::string ver = JlaiEngine::obterVersaoInfo();
            std::cout << ver << "\n";
            return JlaiEngine::estaDisponivel() ? 0 : 1;
        }

        if (arg == "--status" || arg == "status" || arg == "-s")
        {
            std::string st = JlaiEngine::obterStatusInfo();
            std::cout << st;
            return JlaiEngine::estaDisponivel() ? 0 : 1;
        }

        if (arg == "--erro" || arg == "erro" || arg == "error" || arg == "--error")
        {
            TerminalConsole::info(textoJlai("Consultando JLS_AI sobre o ultimo erro...", "Consulting JLS_AI about the latest error..."));
            JlaiResponse resp = JlaiRenderer::explicarUltimoErro();
            if (resp.sucesso)
            {
                JlaiRenderer::imprimirResposta(resp);
                return 0;
            }
            else
            {
                TerminalConsole::aviso(resp.erroDetalhe);
                return resp.exitCode != 0 ? resp.exitCode : 1;
            }
        }
    }

    if (argumentos.size() >= 2 && !execucaoInicial && !(modoDebug && argumentos.size() == 2))
    {
        std::string pergunta;
        if (!modoDebug && argumentos[1] == "ask-b64")
        {
            if (argumentos.size() != 3 || !decodificarBase64(argumentos[2], pergunta))
            {
                TerminalConsole::erro("Uso: jls ai ask-b64 <pergunta-base64-valida>");
                return 1;
            }
        }
        else
        {
            const size_t inicio = modoDebug ? 2 : 1;
            for (size_t i = inicio; i < argumentos.size(); ++i)
                pergunta += (i > inicio ? " " : "") + argumentos[i];
        }

        const bool comandoJlsAi = JlaiRenderer::ehComando(pergunta);
        if (!comandoJlsAi)
            TerminalConsole::info(textoJlai("Consultando JLS_AI...", "Consulting JLS_AI..."));
        JlaiResponse resp = comandoJlsAi
                                ? JlaiEngine::consultar(pergunta, "", modoDebug)
                                : JlaiRenderer::consultar(pergunta, "", modoDebug);
        if (resp.sucesso)
        {
            JlaiRenderer::imprimirResposta(resp);
            return 0;
        }
        else
        {
            TerminalConsole::aviso(resp.erroDetalhe);
            return resp.exitCode != 0 ? resp.exitCode : 1;
        }
    }

    // Modo interativo JLS_AI se chamado sem argumentos extras
    if (!JlaiEngine::estaDisponivel())
    {
        JlaiResponse resp = JlaiEngine::consultar("test");
        TerminalConsole::erro(resp.erroDetalhe.empty() ? "JLS_AI nao esta disponivel." : resp.erroDetalhe);
        return 1;
    }

    std::cout << ThemeManager::aplicar(ColorToken::AI, "\n[ JLShell JLS_AI Assistant v" JLS_VERSION " ]\n");
    std::cout << textoJlai("Digite 'exit' para sair do assistente JLS_AI.", "Type 'exit' to leave the JLS_AI assistant.") << "\n\n";

    if (execucaoInicial)
        executarArquivoComJlai(argumentos[2], modoDebug);

    while (true)
    {
        std::cout << JlaiEngine::obterPrompt() << std::flush;
        std::string linha;
        if (!std::getline(std::cin, linha) || linha == "exit" || linha == "sair")
            break;
        if (linha.empty())
            continue;

        if (linha.rfind(".run ", 0) == 0)
        {
            std::string arquivo = apararSaida(linha.substr(5));
            if (arquivo.size() >= 2 && arquivo.front() == '"' && arquivo.back() == '"')
                arquivo = arquivo.substr(1, arquivo.size() - 2);
            executarArquivoComJlai(arquivo, modoDebug);
            continue;
        }

        const bool comandoJlsAi = JlaiRenderer::ehComando(linha);
        if (!comandoJlsAi)
            TerminalConsole::info(textoJlai("Consultando JLS_AI...", "Consulting JLS_AI..."));
        JlaiResponse resp = comandoJlsAi
                                ? JlaiEngine::consultar(linha, "", modoDebug)
                                : JlaiRenderer::consultar(linha, "", modoDebug);
        if (resp.sucesso)
            JlaiRenderer::imprimirResposta(resp);
        else
            TerminalConsole::aviso(resp.erroDetalhe);
    }
    return 0;
}

int JlsCli::iniciarProjeto(const std::vector<std::string> &argumentos)
{
    const std::string nome = argumentos.size() >= 2 ? argumentos[1] : fs::current_path().filename().string();
    return criarProjeto("projeto", nome) ? 0 : 1;
}

int JlsCli::testar(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() == 2 && (argumentos[1] == "--help" || argumentos[1] == "-h"))
    {
        ajudaComando("test");
        return 0;
    }
    if (argumentos.size() != 1)
    {
        TerminalConsole::erro("jls test nao aceita argumentos nesta versao.\n\nUso:\n  jls test");
        return cliExit(CliExitCode::Usage);
    }
    const fs::path pasta = fs::current_path() / "tests";
    if (!fs::exists(pasta))
    {
        TerminalConsole::info("Nenhuma pasta tests/ encontrada.");
        return 0;
    }
    TestModule::reiniciar();
    int falhasDeArquivo = 0;
    std::vector<fs::path> arquivos;
    for (const auto &entrada : fs::recursive_directory_iterator(pasta))
    {
        if (!entrada.is_regular_file())
            continue;
        const std::string nome = entrada.path().filename().string();
        if (nome.size() < 9 || nome.compare(nome.size() - 9, 9, ".test.jls") != 0)
            continue;

        // Um arquivo descoberto pelo runner precisa usar a biblioteca oficial
        // de testes. Isso evita executar fixtures de integracao (servidores,
        // processos auxiliares etc.) que apenas adotam o mesmo sufixo.
        std::ifstream conteudo(entrada.path(), std::ios::binary);
        const std::string fonte((std::istreambuf_iterator<char>(conteudo)),
                                std::istreambuf_iterator<char>());
        if (fonte.find("#test") != std::string::npos)
            arquivos.push_back(entrada.path());
    }
    std::sort(arquivos.begin(), arquivos.end());
    if (arquivos.empty())
    {
        TerminalConsole::info("Nenhum arquivo *.test.jls com import #test encontrado.");
        return 0;
    }
    for (const auto &arquivo : arquivos)
    {
        Terminal executor;
        if (executor.executarArquivo(arquivo.string()) != 0)
        {
            ++falhasDeArquivo;
            TerminalConsole::erro("Falha ao executar: " + arquivo.filename().string());
        }
    }
    const TestSummary resultado = TestModule::resumo();
    const int totalFalhas = resultado.falhos + falhasDeArquivo;
    std::cout << "\n"
              << resultado.aprovados << (resultado.aprovados == 1 ? " teste passou" : " testes passaram") << "\n"
              << totalFalhas << (totalFalhas == 1 ? " falhou" : " falharam") << "\n";
    return totalFalhas == 0 ? 0 : 1;
}

int JlsCli::formatar(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(
        tail, {{"help", 'h', false}, {"check", '\0', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls fmt --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help")) { ajudaComando("fmt"); return 0; }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Informe um arquivo .jls ou diretorio.\n\nUso:\n  jls fmt [--check] <caminho>");
        return cliExit(CliExitCode::Usage);
    }
    const std::vector<fs::path> files = coletarArquivosJls(fs::u8path(parsed.positionals.front()));
    std::size_t changed = 0;
    for (const fs::path& file : files)
    {
        const std::string source = lerArquivoTexto(file);
        const std::string formatted = formatarFonte(source);
        if (source == formatted) continue;
        ++changed;
        if (!parsed.has("check")) escreverAtomico(file, formatted);
        std::cout << (parsed.has("check") ? "precisa formatar: " : "formatado: ") << file.u8string() << "\n";
    }
    if (parsed.has("check") && changed != 0)
    {
        std::cerr << changed << (changed == 1 ? " arquivo precisa" : " arquivos precisam") << " de formatacao.\n";
        return cliExit(CliExitCode::Failure);
    }
    TerminalConsole::sucesso(std::to_string(files.size()) + " arquivo(s) verificado(s), " +
                             std::to_string(changed) + " alterado(s).");
    return cliExit(CliExitCode::Success);
}

int JlsCli::analisar(const std::vector<std::string> &argumentos)
{
    const std::vector<std::string> tail(argumentos.begin() + 1, argumentos.end());
    const ParsedCommandArguments parsed = ArgumentParser::parse(tail, {{"help", 'h', false}});
    if (!parsed.valid)
    {
        TerminalConsole::erro(parsed.error + "\n\nUse:\n  jls lint --help");
        return cliExit(CliExitCode::Usage);
    }
    if (parsed.has("help")) { ajudaComando("lint"); return 0; }
    if (parsed.positionals.size() != 1)
    {
        TerminalConsole::erro("Informe um arquivo .jls ou diretorio.\n\nUso:\n  jls lint <caminho>");
        return cliExit(CliExitCode::Usage);
    }
    const std::vector<fs::path> files = coletarArquivosJls(fs::u8path(parsed.positionals.front()));
    std::size_t failures = 0;
    for (const fs::path& file : files)
    {
        const std::string source = lerArquivoTexto(file);
        try
        {
            Lexer lexer(source);
            Parser parser(lexer.analisar());
            parser.analisar();
            if (verbose) std::cerr << "[verbose] lint ok: " << file.u8string() << "\n";
        }
        catch (const std::exception& error)
        {
            ++failures;
            const JLErrorDiagnostic diagnostic = JLError::analisar(error.what(), file.u8string());
            JLError::renderizar(diagnostic, source);
        }
    }
    if (failures != 0)
    {
        std::cerr << failures << (failures == 1 ? " arquivo falhou" : " arquivos falharam") << " no lint.\n";
        return cliExit(CliExitCode::Failure);
    }
    TerminalConsole::sucesso("Nenhum erro sintatico em " + std::to_string(files.size()) + " arquivo(s).");
    return cliExit(CliExitCode::Success);
}

int JlsCli::corrigir(const std::vector<std::string> &argumentos)
{
    const std::string arquivo = argumentos.size() >= 2 ? argumentos[1] : "app.jls";
    std::ifstream entrada(arquivo, std::ios::binary);
    if (!entrada)
    {
        TerminalConsole::erro("Arquivo nao encontrado: " + arquivo);
        return 1;
    }

    std::string codigo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
    bool alterado = false;

    if (codigo.find("#htpp") != std::string::npos)
    {
        size_t p = codigo.find("#htpp");
        codigo.replace(p, 5, "#http");
        TerminalConsole::sucesso("Corrigido '#htpp' para '#http'.");
        alterado = true;
    }

    if (alterado)
        escrever(arquivo, codigo);
    else
        TerminalConsole::info("Nenhuma correcao necessaria em " + arquivo);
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
        std::cout << "\n" << target.target << " — " << target.status << "\n";
        for (const auto &tool : target.tools)
            std::cout << "  " << (tool.available ? "[OK] " : "[--] ") << tool.name
                      << (tool.available && !tool.path.empty() ? ": " + tool.path : "") << "\n";
        requestedReady = requestedReady && target.ready;
    }
    return argumentos.size() == 2 && !requestedReady ? cliExit(CliExitCode::Failure) : 0;
}

int JlsCli::atualizarCli(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() >= 2 && argumentos[1] == "--background")
        return UpdateNotifier::backgroundCheck();
    if (argumentos.size() >= 2 && (argumentos[1] == "--help" || argumentos[1] == "-h" || argumentos[1] == "help"))
    {
        ajudaComando("update");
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
    if (info.erro.empty()) UpdateNotifier::record(info);

    if (!info.erro.empty())
    {
        TerminalConsole::erro("Nao foi possivel verificar atualizacoes: " + info.erro);
        TerminalConsole::info("Verifique manualmente em: https://github.com/eohlczinn/JLScript/releases/latest");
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
              << " (atual: " JLS_VERSION ")\n\n";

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

int JlsCli::languageCmd(const std::vector<std::string> &argumentos)
{
    if (argumentos.size() < 2 || argumentos[1] == "help" || argumentos[1] == "--help")
    {
        std::cout << "jls language - Language Development Kit\n\n"
                  << "Uso:\n"
                  << "  jls language run <Linguagem> <arquivo>\n"
                  << "  jls language inspect <Linguagem> <arquivo> --tokens\n"
                  << "  jls language doctor <Linguagem>\n\n"
                  << "A definição é produzida por import #compiler e lang.build().\n";
        return 0;
    }

    const std::string sub = argumentos[1];
    if (sub == "run")
    {
        if (argumentos.size() != 4)
        {
            TerminalConsole::erro("Uso: jls language run <Linguagem> <arquivo>");
            return cliExit(CliExitCode::Usage);
        }
        const fs::path source = fs::u8path(argumentos[3]);
        const LanguageKit::Definition definition = LanguageKit::load(argumentos[2], source);
        return LanguageKit::run(definition, source, std::cout);
    }
    if (sub == "inspect")
    {
        if (argumentos.size() != 5 || argumentos[4] != "--tokens")
        {
            TerminalConsole::erro("Uso: jls language inspect <Linguagem> <arquivo> --tokens");
            return cliExit(CliExitCode::Usage);
        }
        const fs::path source = fs::u8path(argumentos[3]);
        const LanguageKit::Definition definition = LanguageKit::load(argumentos[2], source);
        const std::string code = lerArquivoTexto(source);
        for (const auto& token : LanguageKit::tokenize(definition, code, source.string()))
            std::cout << token.line << ':' << token.column << "  " << token.type << "  " << token.value << '\n';
        return 0;
    }
    if (sub == "doctor")
    {
        if (argumentos.size() != 3)
        {
            TerminalConsole::erro("Uso: jls language doctor <Linguagem>");
            return cliExit(CliExitCode::Usage);
        }
        const LanguageKit::Definition definition = LanguageKit::load(argumentos[2], fs::current_path());
        LanguageKit::validate(definition);
        TerminalConsole::sucesso("Linguagem " + definition.name + " válida para backend bytecode.");
        for (const std::string& feature : definition.features)
            TerminalConsole::info(feature + ": " + LanguageKit::featureStatusName(LanguageKit::featureStatus(feature)));
        return 0;
    }
    TerminalConsole::erro("Subcomando language desconhecido: " + sub + ".");
    return cliExit(CliExitCode::Usage);
}

int JlsCli::selfhostCmd(const std::vector<std::string> &argumentos)
{
    const std::string sub = argumentos.size() >= 2 ? argumentos[1] : "status";
    if (sub == "status")
    {
        std::cout << "JLScript Self Hosting\n\n"
                  << "Bootstrap             C++       READY\n"
                  << "Lexer JLScript         C++       READY\n"
                  << "Parser JLScript        C++       READY\n"
                  << "#compiler LDK          Shared    PARTIAL\n"
                  << "MiniLang bytecode VM   C++       READY\n"
                  << "source_info tool       JLS       READY\n"
                  << "Formatter self-host    JLS       PLANNED\n"
                  << "Compiler self-host     JLS       PLANNED\n\n"
                  << "Self-hosting stage: 1 (experimental)\n";
        return 0;
    }
    if (sub == "test")
    {
        fs::path folder = fs::current_path();
        fs::path tool;
        while (!folder.empty())
        {
            const fs::path candidate = folder / "src" / "jls" / "tools" / "source_info.jls";
            if (fs::is_regular_file(candidate)) { tool = candidate; break; }
            if (folder == folder.root_path()) break;
            folder = folder.parent_path();
        }
        if (tool.empty())
        {
            TerminalConsole::erro("Ferramenta self-host source_info.jls não encontrada a partir do diretório atual.");
            return 1;
        }
        TerminalConsole::info("Executando ferramenta oficial escrita em JLScript: " + tool.string());
        const fs::path previous = fs::current_path();
        fs::current_path(folder);
        try
        {
            const int result = terminal().executarArquivo(tool.string());
            fs::current_path(previous);
            return result;
        }
        catch (...)
        {
            fs::current_path(previous);
            throw;
        }
    }
    TerminalConsole::erro("Uso: jls selfhost [status|test]");
    return cliExit(CliExitCode::Usage);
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

void JlsCli::ajuda() const
{
    std::cout << "JLScript\n\n"
              << "Uso:\n"
              << "  jls\n"
              << "  jls <arquivo.jls> [-- argumentos]\n"
              << "  jls <comando> [opcoes]\n\n"
              << "Comandos:\n"
              << "  run              Executa um arquivo JLScript\n"
              << "  preview          Abre o Device Preview\n"
              << "  targets          Lista targets e status reais\n"
              << "  build            Compila para executavel nativo\n"
              << "  compile          Gera bytecode JLScript\n"
              << "  verify-bytecode  Valida bytecode JLScript\n"
              << "  test             Executa testes do projeto\n"
              << "  fmt              Formata codigo sem remover comentarios\n"
              << "  lint             Analisa sintaxe e diagnosticos\n"
              << "  update           Verifica e instala atualizacoes\n"
              << "  repl             Abre o terminal interativo\n"
              << "  config           Configura a CLI e a JLS AI\n"
              << "  new, create, init Cria ou inicializa projeto\n"
              << "  clean            Remove intermediarios de build\n"
              << "  ai               Abre ou consulta a JLS AI\n"
              << "  doctor           Verifica core e toolchains\n"
              << "  dev              Ferramentas do checkout de desenvolvimento\n\n"
              << "  language         Cria e executa linguagens do #compiler\n"
              << "  selfhost         Status e testes do self-hosting\n\n"
              << "Opcoes globais:\n"
              << "  -h, --help       Mostra esta ajuda\n"
              << "  -v, --version    Mostra a versao\n"
              << "  --no-color       Desativa cores ANSI\n"
              << "  --verbose        Mostra diagnostico interno da CLI\n\n"
              << "Use 'jls <comando> --help' para ajuda especifica.\n";
}

void JlsCli::ajudaComando(const std::string& comando) const
{
    if (comando == "run")
    {
        std::cout << "jls run\n\nUso:\n  jls run <arquivo.jls> [--time] [-- argumentos]\n\n"
                  << "Executa source JLScript com o runtime oficial. Tudo depois de -- e entregue ao programa.\n\n"
                  << "Exemplos:\n  jls run app.jls\n  jls run app.jls -- --porta 3000\n";
        return;
    }
    if (comando == "build")
    {
        std::cout << "jls build\n\nUso:\n  jls build [arquivo.jls] --target windows [--release|--debug]\n"
                  << "  jls build <arquivo.jls> [--release|--debug] [-o <arquivo.exe>]\n\n"
                  << "Opcoes:\n  --release          Otimizacao de release (padrao)\n"
                  << "  --debug            Sem otimizacao e com simbolos de debug\n"
                  << "  -t, --target       Target do aplicativo (windows funcional)\n"
                  << "  --verbose          Detalha arquivos do pacote\n"
                  << "  -o, --output       Caminho do executavel no compilador legado\n\n"
                  << "Com target, usa jls.project quando presente e grava em dist/<target>/<app>/.\n";
        return;
    }
    if (comando == "test")
        std::cout << "jls test\n\nUso:\n  jls test\n\nDescobre e executa tests/**/*.test.jls que importam #test.\n";
    else if (comando == "fmt")
        std::cout << "jls fmt\n\nUso:\n  jls fmt [--check] <arquivo.jls|diretorio>\n";
    else if (comando == "lint")
        std::cout << "jls lint\n\nUso:\n  jls lint <arquivo.jls|diretorio>\n";
    else if (comando == "update")
        std::cout << "jls update\n\nUso:\n  jls update [check]\n\nVerifica, valida e instala uma release oficial.\n";
    else
        std::cout << "Use: jls --help\n";
}

void JlsCli::ajudaDev() const
{
    std::cout << "\n";
    TerminalConsole::caixa("jls dev - PIPELINE DE DESENVOLVIMENTO",
                           "O jls.exe e sempre gerado pelo CMake a partir do estado atual de src/.\n"
                           "Nenhuma copia manual da linguagem: src/ e a fonte de verdade.\n\n"
                           "  jls dev                    Reconstroi, valida runtime/IA/extensao e sincroniza\n"
                           "  jls dev build              Igual a 'jls dev' (padrao)\n"
                           "  jls dev watch              Observa src/, include/ e a versao; ao\n"
                           "                             alterar, reconstroi, testa e reinicia\n"
                           "  jls dev clean              Remove build/ e faz um build limpo do zero\n"
                           "  jls dev status             Mostra versao, raiz, build e sincronizacao\n\n"
                           "A sincronizacao atualiza a raiz e a instalacao local somente depois\n"
                           "que a compilacao e todos os testes forem aprovados.\n\n"
                           "Requisitos: CMake, compilador C++17 e a pasta de desenvolvimento\n"
                           "(CMakeLists.txt + src/). O executavel em execucao nunca e alterado:\n"
                           "a troca ocorre ao encerrar a sessao atual.",
                           ColorToken::Primary);
    std::cout << "\n";
}

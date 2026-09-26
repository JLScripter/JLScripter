#include "terminal.hpp"
#include "jls_cli.hpp"
#include "../errors/jerror.hpp"
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"
#include "console.hpp"
#include "console_win32.hpp"
#include "config_manager.hpp"
#include "theme/theme_manager.hpp"
#include "../ai/jlai_engine.hpp"
#include "../ai/jlai_renderer.hpp"
#include "../ai/jlai_locator.hpp"
#include "../std/json/json_parser.hpp"
#include "../runtime/list.hpp"
#include "../runtime/object.hpp"
#include "source_completeness.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#include <conio.h>
#include <windows.h>
#endif

namespace
{
    const char *textoJlai(const char *portugues, const char *ingles)
    {
        return ConfigManager::carregar().aiLanguage == "en-US" ? ingles : portugues;
    }

    const std::vector<std::string> &comandosJlsAiRegistrados()
    {
        static const std::vector<std::string> comandos = []
        {
            std::vector<std::string> resultado;
            try
            {
                const JlaiEnvironment ambiente = JlaiLocator::obterAmbiente();
                const auto caminho = ambiente.scriptPath.parent_path() / "data" / "commands.json";
                std::ifstream entrada(caminho, std::ios::binary);
                if (!entrada)
                    return resultado;
                const std::string texto((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
                Value raiz = jsonParsear(texto);
                if (raiz.tipo != ValueType::OBJECT || !raiz.objeto || !raiz.objeto->existe("commands"))
                    return resultado;
                Value listaComandos = raiz.objeto->obter("commands");
                if (listaComandos.tipo != ValueType::LISTA || !listaComandos.lista)
                    return resultado;
                for (const Value &item : listaComandos.lista->valores)
                {
                    if (item.tipo != ValueType::OBJECT || !item.objeto || !item.objeto->existe("names"))
                        continue;
                    Value nomes = item.objeto->obter("names");
                    if (nomes.tipo != ValueType::LISTA || !nomes.lista)
                        continue;
                    for (const Value &nome : nomes.lista->valores)
                        if (nome.tipo == ValueType::STRING)
                            resultado.push_back(nome.texto);
                }
            }
            catch (...)
            {
            }
            return resultado;
        }();
        return comandos;
    }
}

Terminal::Terminal()
{
    TerminalConsole::inicializar();
}

void Terminal::banner()
{
    std::cout << ThemeManager::aplicar(ColorToken::Title, "JLScript " JLS_VERSION) << "\n"
              << ThemeManager::aplicar(ColorToken::Secondary,
#ifdef _WIN32
                                       "Windows " JLS_ARCH
#else
                                       JLS_ARCH
#endif
                                       )
              << "\n\n"
              << "Digite \"ajuda\" para ajuda.\n"
              << "Digite \"sair\" para fechar.\n\n";
}

void Terminal::ajuda()
{
    std::cout << "\n";
    TerminalConsole::caixa("AJUDA DO JLSHELL",
                           ".help                   - Mostra esta ajuda\n"
                           ".version                - Exibe a versao oficial (v" JLS_VERSION ")\n"
                           ".info                   - Status dos componentes do sistema\n"
                           ".history                - Historico de comandos executados\n"
                           ".load <arquivo.jls>     - Carrega e executa um script\n"
                           ".debug                  - Alterna o modo de depuracao\n"
                           ".clear                  - Limpa a tela do terminal\n"
                           ".exit                   - Encerra o JLShell\n\n"
                           "lib install <nome>      - Instala uma biblioteca\n"
                           "lib remove <nome>       - Remove uma biblioteca\n"
                           "lib search <nome>       - Pesquisa bibliotecas\n"
                           "lib list                - Lista bibliotecas instaladas\n\n"
                           "jlai <pergunta>         - Pergunta diretamente a JLS_AI\n"
                           "jls ai error            - Pede explicacao para o ultimo erro",
                           ColorToken::Primary);
    std::cout << "\n";
}

void Terminal::versao()
{
    std::cout << "\n"
              << ThemeManager::aplicar(ColorToken::Success, "JLScript v" JLS_VERSION " | JLShell v" JLS_VERSION) << "\n\n";
}

void Terminal::info()
{
    std::cout << "\n";
    TerminalConsole::caixa("INFORMACOES DO SISTEMA",
                           "Nome       : JLShell\n"
                           "Linguagem  : JLScript\n"
                           "Versao     : " JLS_VERSION "\n"
                           "Status     : [ OK ] Lexer | Parser | AST | Interpreter | Runtime | Package Manager\n"
                           "Assistente : JLS_AI " +
                               (JlaiEngine::estaDisponivel() ? ThemeManager::aplicar(ColorToken::Success, "[ Online ]") : ThemeManager::aplicar(ColorToken::Warning, "[ Indisponivel ]")),
                           ColorToken::Info);
    std::cout << "\n";
}

void Terminal::mostrarHistorico()
{
    std::cout << "\n"
              << ThemeManager::aplicar(ColorToken::Title, "=== HISTORICO DE COMANDOS ===") << "\n";
    if (historico.empty())
    {
        TerminalConsole::aviso("Nenhum comando foi executado nesta sessao.");
        return;
    }

    for (size_t i = 0; i < historico.size(); ++i)
    {
        std::cout << ThemeManager::aplicar(ColorToken::Secondary, "[" + std::to_string(i + 1) + "] ")
                  << historico[i] << "\n";
    }
    std::cout << "\n";
}

void Terminal::limpar()
{
    TerminalConsole::limpar();
}

void Terminal::carregarArquivo(const std::string &caminho)
{
    if (caminho.empty())
    {
        TerminalConsole::erro("Nenhum arquivo foi informado. Uso: .load arquivo.jls");
        return;
    }

    executarArquivo(caminho);
}

void Terminal::debug()
{
    debugMode = !debugMode;
    if (debugMode)
        TerminalConsole::sucesso("Modo Debug ATIVADO. Tokens, AST e detalhes da execucao serao exibidos.");
    else
        TerminalConsole::aviso("Modo Debug DESATIVADO.");
}

int Terminal::executarLinha(const std::string &codigo, const std::string &arquivo, bool exibirResultado)
{
    if (codigo.empty())
        return 0;
    if (debugMode)
    {
        TerminalConsole::info("Executando codigo" + (arquivo.empty() ? std::string{} : " de " + arquivo));
    }

    ExecutionOptions options;
    options.captureLastExpression = exibirResultado;
    options.verbose = debugMode;
    ExecutionResult result = executionEngine.executeSource(codigo, arquivo, options);
    if (result.success)
    {
        if (result.hasDisplayValue)
            std::cout << result.value.toString() << "\n";
        if (debugMode)
            TerminalConsole::sucesso("Execucao concluida.");
        return 0;
    }
    if (result.interrupted)
    {
        TerminalConsole::aviso("Execucao interrompida por Ctrl+C.");
        return 130;
    }
    JLError::salvarUltimoErro(result.diagnostic, codigo);
    JLError::renderizar(result.diagnostic, codigo);
    if (result.diagnostic.code != JLErrorCode::DEVICE_CONNECTION)
        std::cerr << ThemeManager::aplicar(ColorToken::AI, "Dica: use 'jls ai error' para explicar este erro.\n");
    return result.exitCode;
}

bool Terminal::comando(const std::string &linha)
{
    if (linha == "jlai" || linha == "jlsai")
    {
        jlaiMode = !jlaiMode;
        if (jlaiMode)
            std::cout << ThemeManager::aplicar(ColorToken::AI, "\n[ Modo JLS_AI ativado. Digite suas duvidas ou 'exit' para voltar ao JLShell ]\n\n");
        else
            std::cout << ThemeManager::aplicar(ColorToken::Info, "\n[ Modo JLS_AI desativado. Voltando ao JLShell ]\n\n");
        return true;
    }

    if (linha.rfind("jlai ", 0) == 0 || linha.rfind("jlsai ", 0) == 0)
    {
        const size_t inicio = linha.rfind("jlsai ", 0) == 0 ? 6 : 5;
        const std::string pergunta = linha.substr(inicio);
        if (pergunta == "error" || pergunta == "erro")
        {
            TerminalConsole::info(textoJlai("Consultando JLS_AI sobre o ultimo erro...", "Consulting JLS_AI about the latest error..."));
            JlaiResponse resp = JlaiRenderer::explicarUltimoErro();
            if (resp.sucesso)
                JlaiRenderer::imprimirResposta(resp);
            else
                TerminalConsole::aviso(resp.erroDetalhe);
        }
        else
        {
            const bool comandoJlsAi = JlaiRenderer::ehComando(pergunta);
            if (!comandoJlsAi)
                TerminalConsole::info(textoJlai("Consultando JLS_AI...", "Consulting JLS_AI..."));
            JlaiResponse resp = comandoJlsAi
                                    ? JlaiEngine::consultar(pergunta)
                                    : JlaiRenderer::consultar(pergunta);
            if (resp.sucesso)
                JlaiRenderer::imprimirResposta(resp);
            else
                TerminalConsole::aviso(resp.erroDetalhe);
        }
        return true;
    }

    if (linha.rfind("jls ", 0) == 0)
    {
        std::stringstream entrada(linha.substr(4));
        std::vector<std::string> argumentos;
        std::string arg;
        while (entrada >> arg)
            argumentos.push_back(arg);

        JlsCli cli(*this);
        cli.executar(argumentos);
        return true;
    }

    if (linha.rfind("lib", 0) == 0)
    {
        std::stringstream entrada(linha);
        std::string cmd, acao, pacote;
        entrada >> cmd >> acao >> pacote;

        if (acao.empty())
        {
            TerminalConsole::caixa("PACKAGE MANAGER",
                                   "lib install <pacote>  - Instala um pacote\n"
                                   "lib remove <pacote>   - Remove um pacote\n"
                                   "lib search <pacote>   - Pesquisa um pacote\n"
                                   "lib list              - Lista pacotes instalados",
                                   ColorToken::Info);
            return true;
        }

        if (acao == "install")
        {
            if (pacote.empty())
            {
                TerminalConsole::erro("Informe o nome do pacote. Ex: lib install json");
                return true;
            }
            TerminalConsole::info("Instalando pacote '" + pacote + "'...");
            package.install(pacote);
            TerminalConsole::sucesso("Processo de instalacao concluido.");
            return true;
        }
        if (acao == "remove")
        {
            if (pacote.empty())
            {
                TerminalConsole::erro("Informe o nome do pacote. Ex: lib remove json");
                return true;
            }
            TerminalConsole::aviso("Removendo pacote '" + pacote + "'...");
            package.remove(pacote);
            return true;
        }
        if (acao == "search")
        {
            if (pacote.empty())
            {
                TerminalConsole::erro("Informe o nome do pacote. Ex: lib search math");
                return true;
            }
            TerminalConsole::info("Pesquisando pacote '" + pacote + "'...");
            package.search(pacote);
            return true;
        }
        if (acao == "list")
        {
            package.list();
            return true;
        }

        TerminalConsole::erro("Comando desconhecido: " + acao);
        return true;
    }

    if (linha == ".help" || linha == "ajuda")
    {
        ajuda();
        return true;
    }
    if (linha == ".version" || linha == "versao")
    {
        versao();
        return true;
    }
    if (linha == ".info" || linha == "info")
    {
        info();
        return true;
    }
    if (linha == ".history" || linha == "historico")
    {
        mostrarHistorico();
        return true;
    }
    if (linha == ".debug")
    {
        debug();
        return true;
    }
    if (linha == ".clear" || linha == "limpar")
    {
        limpar();
        return true;
    }
    if (linha.rfind(".load ", 0) == 0)
    {
        carregarArquivo(linha.substr(6));
        return true;
    }
    if (linha == ".exit" || linha == ".quit" || linha == ".sair" || linha == "sair")
    {
        return false;
    }

    return true;
}

std::string Terminal::autoCompletar(const std::string &parcial)
{
    if (jlaiMode && !parcial.empty() && parcial[0] == '.')
    {
        for (const auto &item : comandosJlsAiRegistrados())
            if (item.rfind(parcial, 0) == 0 && item.size() > parcial.size())
                return item;
        return parcial;
    }
    static const std::vector<std::string> candidatos = {
        ".help", ".version", ".info", ".history", ".load", ".debug", ".clear", ".exit",
        "lib install", "lib remove", "lib search", "lib list",
        "jls run", "jls compile", "jls build", "jls test", "jls fmt", "jls lint", "jls doctor", "jls config", "jls ai",
        "jlai", "jlai error", "mostrar", "va", "func", "retorne", "se", "senao", "enquanto", "para", "class", "import"};

    for (const auto &item : candidatos)
    {
        if (item.rfind(parcial, 0) == 0 && item.size() > parcial.size())
            return item;
    }
    return parcial;
}

std::string Terminal::lerLinhaComNavegacao(const std::string &promptStr)
{
    ConsoleWin32::configurarModoRepl();
    std::cout << promptStr << std::flush;

#ifdef _WIN32
    if (!ConsoleWin32::stdinInterativo())
    {
        std::string line;
        if (!std::getline(std::cin, line))
            return std::string(1, '\x04');
        return line;
    }

    std::string buffer;
    size_t histIndex = historico.size();

    while (true)
    {
        wint_t ch = _getwch();
        if (ch == 0 || ch == 224) // Tecla de direcao / especial
        {
            const wint_t code = _getwch();
            if (code == 72) // Seta para CIMA (Histórico anterior)
            {
                if (!historico.empty() && histIndex > 0)
                {
                    --histIndex;
                    // Limpar linha atual na tela
                    std::cout << "\r" << promptStr << std::string(buffer.size(), ' ') << "\r" << promptStr;
                    buffer = historico[histIndex];
                    std::cout << buffer << std::flush;
                }
            }
            else if (code == 80) // Seta para BAIXO (Histórico recente)
            {
                if (histIndex + 1 < historico.size())
                {
                    ++histIndex;
                    std::cout << "\r" << promptStr << std::string(buffer.size(), ' ') << "\r" << promptStr;
                    buffer = historico[histIndex];
                    std::cout << buffer << std::flush;
                }
                else if (histIndex + 1 == historico.size())
                {
                    histIndex = historico.size();
                    std::cout << "\r" << promptStr << std::string(buffer.size(), ' ') << "\r" << promptStr;
                    buffer.clear();
                }
            }
        }
        else if (ch == 3) // Ctrl+C: cancela somente a linha/bloco atual.
        {
            std::cout << "^C\n";
            return std::string(1, '\x03');
        }
        else if (ch == 4 || ch == 26) // Ctrl+D / Ctrl+Z
        {
            std::cout << "\n";
            return std::string(1, '\x04');
        }
        else if (ch == 12) // Ctrl+L
        {
            TerminalConsole::limpar();
            std::cout << promptStr << buffer << std::flush;
        }
        else if (ch == '\r' || ch == '\n') // ENTER
        {
            std::cout << "\n";
            return buffer;
        }
        else if (ch == '\b') // BACKSPACE
        {
            if (!buffer.empty())
            {
                do { buffer.pop_back(); }
                while (!buffer.empty() && (static_cast<unsigned char>(buffer.back()) & 0xC0) == 0x80);
                std::cout << "\b \b" << std::flush;
            }
        }
        else if (ch == '\t') // TAB (Autocomplete)
        {
            std::string comp = autoCompletar(buffer);
            if (comp != buffer)
            {
                std::cout << "\r" << promptStr << std::string(buffer.size(), ' ') << "\r" << promptStr;
                buffer = comp;
                std::cout << buffer << std::flush;
            }
        }
        else if (ch >= 32) // Unicode recebido pelo console Windows.
        {
            wchar_t utf16[2] = {static_cast<wchar_t>(ch), 0};
            int length = 1;
            if (ch >= 0xD800 && ch <= 0xDBFF)
            {
                const wint_t low = _getwch();
                if (low >= 0xDC00 && low <= 0xDFFF)
                {
                    utf16[1] = static_cast<wchar_t>(low);
                    length = 2;
                }
            }
            const int required = WideCharToMultiByte(CP_UTF8, 0, utf16, length, nullptr, 0, nullptr, nullptr);
            std::string encoded(static_cast<std::size_t>(required), '\0');
            WideCharToMultiByte(CP_UTF8, 0, utf16, length, encoded.data(), required, nullptr, nullptr);
            buffer += encoded;
            std::cout << encoded << std::flush;
        }
    }
#else
    std::string linha;
    if (!std::getline(std::cin, linha))
        return "";
    return linha;
#endif
}

void Terminal::iniciar()
{
    persistentHistory.load();
    historico = persistentHistory.entries();
    banner();

    std::string codigoBloco;

    while (true)
    {
        std::string promptAtual;
        if (jlaiMode)
        {
            promptAtual = JlaiEngine::obterPrompt();
        }
        else if (!codigoBloco.empty())
        {
            promptAtual = ThemeManager::aplicar(ColorToken::Secondary, "...> ");
        }
        else
        {
            promptAtual = ThemeManager::aplicar(ColorToken::Prompt, "jls> ");
        }

        std::string linha = lerLinhaComNavegacao(promptAtual);

        if (linha == std::string(1, '\x04')) break;
        if (linha == std::string(1, '\x03'))
        {
            codigoBloco.clear();
            continue;
        }

        if (linha.empty() && codigoBloco.empty())
            continue;

        if (jlaiMode)
        {
            if (linha == "exit" || linha == "sair" || linha == ".exit")
            {
                jlaiMode = false;
                std::cout << ThemeManager::aplicar(ColorToken::Info, "\n[ Modo JLS_AI desativado. Voltando ao JLShell ]\n\n");
                continue;
            }

            const bool comandoJlsAi = JlaiRenderer::ehComando(linha);
            if (!comandoJlsAi)
                TerminalConsole::info(textoJlai("Consultando JLS_AI...", "Consulting JLS_AI..."));
            JlaiResponse resp = comandoJlsAi
                                    ? JlaiEngine::consultar(linha)
                                    : JlaiRenderer::consultar(linha);
            if (resp.sucesso)
                JlaiRenderer::imprimirResposta(resp);
            else
                TerminalConsole::aviso(resp.erroDetalhe);

            continue;
        }

        if (codigoBloco.empty() && !linha.empty())
        {
            historico.push_back(linha);
            persistentHistory.add(linha);
            if (!comando(linha))
                break;

            if (linha[0] == '.' ||
                linha == "ajuda" || linha == "sair" || linha == "limpar" ||
                linha == "versao" || linha == "historico" || linha == "info" ||
                linha.rfind("lib", 0) == 0 ||
                linha.rfind("jls ", 0) == 0 ||
                linha == "jlai" ||
                linha == "jlsai" ||
                linha.rfind("jlai ", 0) == 0 ||
                linha.rfind("jlsai ", 0) == 0)
            {
                continue;
            }
        }

        codigoBloco += linha + "\n";

        if (SourceCompleteness::classify(codigoBloco) != SourceState::Incomplete)
        {
            ConsoleWin32::configurarModoExecucao();
            executarLinha(codigoBloco, "<repl>", true);
            codigoBloco.clear();
        }
    }
}

int Terminal::executarArquivo(const std::string &caminho)
{
    if (caminho.empty())
        return 2;

    if (debugMode)
        TerminalConsole::info("Executando arquivo: " + caminho);
    ConsoleWin32::configurarModoExecucao();
    ExecutionResult result = executionEngine.executeFile(std::filesystem::u8path(caminho),
        ExecutionOptions{true, false, debugMode});
    if (result.success) return 0;
    if (result.interrupted)
    {
        TerminalConsole::aviso("Execucao interrompida por Ctrl+C.");
        return 130;
    }
    JLError::salvarUltimoErro(result.diagnostic, result.source);
    JLError::renderizar(result.diagnostic, result.source);
    if (result.diagnostic.code != JLErrorCode::DEVICE_CONNECTION)
        std::cerr << ThemeManager::aplicar(ColorToken::AI, "Dica: use 'jls ai error' para explicar este erro.\n");
    return result.exitCode;
}

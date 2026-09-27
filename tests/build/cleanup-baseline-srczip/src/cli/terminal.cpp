#include "terminal.hpp"
#include "jls_cli.hpp"
#include "../errors/jerror.hpp"
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"
#include "../api/http_server.hpp"
#include "../std/time/time_runtime.hpp"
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

namespace
{
BOOL WINAPI tratarControleServidor(DWORD evento)
{
    // CTRL_CLOSE/CTRL_SHUTDOWN não são um pedido explícito de parar o
    // servidor e alguns hosts de terminal os emitem ao trocar o processo em
    // primeiro plano. Apenas Ctrl+C/Ctrl+Break acionam o lifecycle.
    if (evento == CTRL_C_EVENT || evento == CTRL_BREAK_EVENT)
    {
        HttpServer::solicitarParada();
        TimeRuntime::solicitarParada();
        return TRUE;
    }
    return FALSE;
}
}
#endif

namespace
{
const char* textoJlai(const char* portugues, const char* ingles)
{
    return ConfigManager::carregar().aiLanguage == "en-US" ? ingles : portugues;
}

const std::vector<std::string>& comandosJlsAiRegistrados()
{
    static const std::vector<std::string> comandos = [] {
        std::vector<std::string> resultado;
        try
        {
            const JlaiEnvironment ambiente = JlaiLocator::obterAmbiente();
            const auto caminho = ambiente.scriptPath.parent_path() / "data" / "commands.json";
            std::ifstream entrada(caminho, std::ios::binary);
            if (!entrada) return resultado;
            const std::string texto((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
            Value raiz = jsonParsear(texto);
            if (raiz.tipo != ValueType::OBJECT || !raiz.objeto || !raiz.objeto->existe("commands"))
                return resultado;
            Value listaComandos = raiz.objeto->obter("commands");
            if (listaComandos.tipo != ValueType::LISTA || !listaComandos.lista) return resultado;
            for (const Value& item : listaComandos.lista->valores)
            {
                if (item.tipo != ValueType::OBJECT || !item.objeto || !item.objeto->existe("names")) continue;
                Value nomes = item.objeto->obter("names");
                if (nomes.tipo != ValueType::LISTA || !nomes.lista) continue;
                for (const Value& nome : nomes.lista->valores)
                    if (nome.tipo == ValueType::STRING) resultado.push_back(nome.texto);
            }
        }
        catch (...) {}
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
    TerminalConsole::limpar();

    const int largura = TerminalConsole::obterLargura();
    if (largura <= 55)
    {
        // Modo compacto para terminais pequenos
        std::cout << ThemeManager::aplicar(ColorToken::Title, "=== JLShell v" JLS_VERSION " ===") << "\n";
        std::cout << ThemeManager::aplicar(ColorToken::Secondary, "Ambiente oficial da JLScript") << "\n\n";
        std::cout << ThemeManager::aplicar(ColorToken::Command, ".help") << "  | "
                  << ThemeManager::aplicar(ColorToken::Command, ".version") << " | "
                  << ThemeManager::aplicar(ColorToken::Command, ".exit") << "\n\n";
        return;
    }

    std::string cabecalho =
        "╭───────────────────────────────────────────────────╮\n"
        "│                      JLShell                      │\n"
        "│                      v" JLS_VERSION "                       │\n"
        "│                                                   │\n"
        "│       Ambiente oficial de terminal da JLScript    │\n"
        "╰───────────────────────────────────────────────────╯\n";

    std::cout << ThemeManager::aplicar(ColorToken::Title, cabecalho) << "\n";

    std::cout << ThemeManager::aplicar(ColorToken::Title, "Comandos Principais:\n");
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, ".help") << "     - Exibe ajuda e atalhos\n";
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, ".version") << "  - Exibe a versão instalada\n";
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, ".info") << "     - Informações do ambiente\n";
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, ".load") << "     - Carrega e executa um arquivo .jls\n";
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, ".clear") << "    - Limpa a tela do terminal\n";
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, ".exit") << "     - Sai do JLShell\n\n";

    std::cout << ThemeManager::aplicar(ColorToken::Title, "Gerenciador de Pacotes:\n");
    std::cout << "  " << ThemeManager::aplicar(ColorToken::Command, "lib install <pacote>") << " | "
              << ThemeManager::aplicar(ColorToken::Command, "lib remove") << " | "
              << ThemeManager::aplicar(ColorToken::Command, "lib list") << "\n\n";

    std::cout << ThemeManager::aplicar(ColorToken::Title, "Assistente JLS_AI:\n");
    std::cout << "  " << ThemeManager::aplicar(ColorToken::AI, "jls ai") << " ou "
              << ThemeManager::aplicar(ColorToken::AI, "jlai") << " - Abre o modo interativo com a JLS_AI\n\n";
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
    std::cout << "\n" << ThemeManager::aplicar(ColorToken::Success, "JLScript v" JLS_VERSION " | JLShell v" JLS_VERSION) << "\n\n";
}

void Terminal::info()
{
    std::cout << "\n";
    TerminalConsole::caixa("INFORMACOES DO SISTEMA",
        "Nome       : JLShell\n"
        "Linguagem  : JLScript\n"
        "Versao     : " JLS_VERSION "\n"
        "Status     : [ OK ] Lexer | Parser | AST | Interpreter | Runtime | Package Manager\n"
        "Assistente : JLS_AI " + (JlaiEngine::estaDisponivel() ? ThemeManager::aplicar(ColorToken::Success, "[ Online ]") : ThemeManager::aplicar(ColorToken::Warning, "[ Indisponivel ]")),
        ColorToken::Info);
    std::cout << "\n";
}

void Terminal::mostrarHistorico()
{
    std::cout << "\n" << ThemeManager::aplicar(ColorToken::Title, "=== HISTORICO DE COMANDOS ===") << "\n";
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
    banner();
}

void Terminal::carregarArquivo(const std::string& caminho)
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

bool Terminal::executarLinha(const std::string& codigo, const std::string& arquivo)
{
    if (codigo.empty()) return true;

    try
    {
        if (debugMode)
        {
            TerminalConsole::info("Executando codigo:\n" + codigo);
        }

        Lexer lexer(codigo);
        auto tokens = lexer.analisar();

        if (debugMode)
            TerminalConsole::info("Lexer finalizado: " + std::to_string(tokens.size()) + " tokens gerados.");

        Parser parser(tokens);
        auto arvore = parser.analisar();

        if (debugMode)
            TerminalConsole::info("Parser finalizado com sucesso.");

        interpretador.executar(arvore);

        // O runtime, e não o código JL do usuário, mantém o processo vivo.
        // O handler de console só fica ativo enquanto existe servidor.
        if (interpretador.temServidoresAtivos() || interpretador.temTimersAtivos())
        {
#ifdef _WIN32
            SetConsoleCtrlHandler(tratarControleServidor, TRUE);
#endif
            if (interpretador.temTimersAtivos()) interpretador.aguardarTimers();
            if (interpretador.temServidoresAtivos()) interpretador.aguardarServidores();
#ifdef _WIN32
            SetConsoleCtrlHandler(tratarControleServidor, FALSE);
#endif
        }

        if (debugMode)
            TerminalConsole::sucesso("Execucao concluida.");
        return true;
    }
    catch (const std::exception& erro)
    {
        const JLErrorDiagnostic diagnostico = JLError::analisar(erro.what(), arquivo);
        JLError::salvarUltimoErro(diagnostico, codigo);
        JLError::renderizar(diagnostico, codigo);
        if (diagnostico.code != JLErrorCode::DEVICE_CONNECTION)
            std::cout << ThemeManager::aplicar(ColorToken::AI, "💡 [JLS_AI] Para uma explicacao didatica deste erro, digite: jls ai error\n\n");
        return false;
    }
}

bool Terminal::comando(const std::string& linha)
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
            if (!comandoJlsAi) TerminalConsole::info(textoJlai("Consultando JLS_AI...", "Consulting JLS_AI..."));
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
        while (entrada >> arg) argumentos.push_back(arg);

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
            if (pacote.empty()) { TerminalConsole::erro("Informe o nome do pacote. Ex: lib install json"); return true; }
            TerminalConsole::info("Instalando pacote '" + pacote + "'...");
            package.install(pacote);
            TerminalConsole::sucesso("Processo de instalacao concluido.");
            return true;
        }
        if (acao == "remove")
        {
            if (pacote.empty()) { TerminalConsole::erro("Informe o nome do pacote. Ex: lib remove json"); return true; }
            TerminalConsole::aviso("Removendo pacote '" + pacote + "'...");
            package.remove(pacote);
            return true;
        }
        if (acao == "search")
        {
            if (pacote.empty()) { TerminalConsole::erro("Informe o nome do pacote. Ex: lib search math"); return true; }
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

    if (linha == ".help") { ajuda(); return true; }
    if (linha == ".version") { versao(); return true; }
    if (linha == ".info") { info(); return true; }
    if (linha == ".history") { mostrarHistorico(); return true; }
    if (linha == ".debug") { debug(); return true; }
    if (linha == ".clear") { limpar(); return true; }
    if (linha.rfind(".load ", 0) == 0) { carregarArquivo(linha.substr(6)); return true; }
    if (linha == ".exit" || linha == ".quit" || linha == ".sair")
    {
        TerminalConsole::aviso("Encerrando JLShell...");
        return false;
    }

    return true;
}

std::string Terminal::autoCompletar(const std::string& parcial)
{
    if (jlaiMode && !parcial.empty() && parcial[0] == '.')
    {
        for (const auto& item : comandosJlsAiRegistrados())
            if (item.rfind(parcial, 0) == 0 && item.size() > parcial.size())
                return item;
        return parcial;
    }
    static const std::vector<std::string> candidatos = {
        ".help", ".version", ".info", ".history", ".load", ".debug", ".clear", ".exit",
        "lib install", "lib remove", "lib search", "lib list",
        "jls run", "jls compile", "jls build", "jls test", "jls fmt", "jls lint", "jls doctor", "jls config", "jls ai",
        "jlai", "jlai error", "mostrar", "va", "func", "retorne", "se", "senao", "enquanto", "para", "class", "import"
    };

    for (const auto& item : candidatos)
    {
        if (item.rfind(parcial, 0) == 0 && item.size() > parcial.size())
            return item;
    }
    return parcial;
}

std::string Terminal::lerLinhaComNavegacao(const std::string& promptStr)
{
    ConsoleWin32::configurarModoRepl();
    std::cout << promptStr << std::flush;

#ifdef _WIN32
    std::string buffer;
    size_t histIndex = historico.size();

    while (true)
    {
        int ch = _getch();
        if (ch == 0 || ch == 224) // Tecla de direcao / especial
        {
            int code = _getch();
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
        else if (ch == '\r' || ch == '\n') // ENTER
        {
            std::cout << "\n";
            return buffer;
        }
        else if (ch == '\b') // BACKSPACE
        {
            if (!buffer.empty())
            {
                buffer.pop_back();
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
        else if (ch >= 32 && ch <= 126) // Caracteres imprimíveis
        {
            buffer += static_cast<char>(ch);
            std::cout << static_cast<char>(ch) << std::flush;
        }
    }
#else
    std::string linha;
    if (!std::getline(std::cin, linha)) return "";
    return linha;
#endif
}

void Terminal::iniciar()
{
    banner();

    std::string codigoBloco;
    int nivelBloco = 0;

    while (true)
    {
        std::string promptAtual;
        if (jlaiMode)
        {
            promptAtual = JlaiEngine::obterPrompt();
        }
        else if (nivelBloco > 0)
        {
            promptAtual = ThemeManager::aplicar(ColorToken::Secondary, "...> ");
        }
        else
        {
            promptAtual = ThemeManager::aplicar(ColorToken::Prompt, "jls v" JLS_VERSION "> ");
        }

        std::string linha = lerLinhaComNavegacao(promptAtual);

        if (linha.empty() && nivelBloco == 0)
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
            if (!comandoJlsAi) TerminalConsole::info(textoJlai("Consultando JLS_AI...", "Consulting JLS_AI..."));
            JlaiResponse resp = comandoJlsAi
                ? JlaiEngine::consultar(linha)
                : JlaiRenderer::consultar(linha);
            if (resp.sucesso)
                JlaiRenderer::imprimirResposta(resp);
            else
                TerminalConsole::aviso(resp.erroDetalhe);

            continue;
        }

        if (nivelBloco == 0 && !linha.empty())
        {
            historico.push_back(linha);
            if (!comando(linha)) break;

            if (linha[0] == '.' ||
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

        for (char c : linha)
        {
            if (c == '{' || c == '(' || c == '[') nivelBloco++;
            if (c == '}' || c == ')' || c == ']') nivelBloco = std::max(0, nivelBloco - 1);
        }

        if (nivelBloco == 0)
        {
            executarLinha(codigoBloco);
            codigoBloco.clear();
        }
    }
}

bool Terminal::executarArquivo(const std::string& caminho)
{
    if (caminho.empty())
        throw std::runtime_error("Nenhum arquivo foi informado.");

    std::ifstream arquivo(caminho, std::ios::binary);
    if (!arquivo)
        throw std::runtime_error("Arquivo nao encontrado: " + caminho);

    std::stringstream buffer;
    buffer << arquivo.rdbuf();

    if (debugMode)
        TerminalConsole::info("Executando arquivo: " + caminho);

    return executarLinha(buffer.str(), caminho);
}

#include "application/cli/jls_cli.hpp"
#include "application/cli/console.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/ai/jlai_engine.hpp"
#include "application/ai/jlai_renderer.hpp"
#include "jls_version.hpp"

#include <cctype>
#include <filesystem>
#include <iostream>
#include <sstream>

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
            const auto status = JlaiEngine::verificarStatus();
            std::cout << status.resposta;
            return status.exitCode;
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
            return resp.comandoSucesso ? 0 : 1;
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

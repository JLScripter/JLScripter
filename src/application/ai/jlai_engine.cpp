#include "application/ai/jlai_engine.hpp"
#include "application/ai/jlai_locator.hpp"
#include "application/ai/process_runner.hpp"
#include "application/ai/tools/tool_manager.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/cli/config_manager.hpp"
#include "application/cli/user_paths.hpp"
#include "std/json/json_parser.hpp"
#include "runtime/core/object.hpp"

#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iostream>
#include <random>
#include "std/console/console.hpp"

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace
{
    std::string escaparJsonString(const std::string &input)
    {
        std::string out;
        for (char c : input)
        {
            switch (c)
            {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20)
                {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                    out += buf;
                }
                else
                {
                    out += c;
                }
                break;
            }
        }
        return out;
    }
    std::string codificarBase64(const std::string &entrada)
    {
        static constexpr char tabela[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string saida;
        size_t i = 0;
        while (i + 2 < entrada.size())
        {
            const unsigned valor = (static_cast<unsigned char>(entrada[i]) << 16) |
                                   (static_cast<unsigned char>(entrada[i + 1]) << 8) | static_cast<unsigned char>(entrada[i + 2]);
            saida += tabela[(valor >> 18) & 63];
            saida += tabela[(valor >> 12) & 63];
            saida += tabela[(valor >> 6) & 63];
            saida += tabela[valor & 63];
            i += 3;
        }
        if (i < entrada.size())
        {
            const unsigned valor = (static_cast<unsigned char>(entrada[i]) << 16) |
                                   (i + 1 < entrada.size() ? static_cast<unsigned char>(entrada[i + 1]) << 8 : 0);
            saida += tabela[(valor >> 18) & 63];
            saida += tabela[(valor >> 12) & 63];
            saida += i + 1 < entrada.size() ? tabela[(valor >> 6) & 63] : '=';
            saida += '=';
        }
        return saida;
    }

    std::string lerUltimoErroArquivo()
    {
        const fs::path cache = fs::current_path() / ".jls-cache" / "last-error.txt";
        std::ifstream arq(cache);
        if (!arq)
            return "";
        std::stringstream ss;
        ss << arq.rdbuf();
        return ss.str();
    }

    std::string garantirUtf8(const std::string &texto)
    {
#ifdef _WIN32
        auto valido = [&texto]()
        {
            for (size_t i = 0; i < texto.size();)
            {
                const unsigned char c = static_cast<unsigned char>(texto[i]);
                if (c < 0x80)
                {
                    ++i;
                    continue;
                }
                size_t extra = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 && c <= 0xEF ? 2
                                                        : c >= 0xC2 && c <= 0xDF   ? 1
                                                                                   : 99;
                if (extra == 99 || i + extra >= texto.size())
                    return false;
                for (size_t j = 1; j <= extra; ++j)
                    if ((static_cast<unsigned char>(texto[i + j]) & 0xC0) != 0x80)
                        return false;
                i += extra + 1;
            }
            return true;
        };
        if (valido())
            return texto;
        const int wideLength = MultiByteToWideChar(CP_ACP, 0, texto.data(), static_cast<int>(texto.size()), nullptr, 0);
        if (wideLength <= 0)
            return texto;
        std::wstring wide(wideLength, L'\0');
        MultiByteToWideChar(CP_ACP, 0, texto.data(), static_cast<int>(texto.size()), wide.data(), wideLength);
        const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLength, nullptr, 0, nullptr, nullptr);
        std::string utf8(utf8Length, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLength, utf8.data(), utf8Length, nullptr, nullptr);
        return utf8;
#else
        return texto;
#endif
    }

    std::string idConversaJlshell()
    {
        static const std::string id = []
        {
            const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
#ifdef _WIN32
            return "jlshell-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(tick);
#else
            return "jlshell-" + std::to_string(tick);
#endif
        }();
        return id;
    }
}

std::string JlaiEngine::obterNome()
{
    const JlsConfig cfg = ConfigManager::carregar();
    return cfg.aiName.empty() ? "JLS_AI" : cfg.aiName;
}

std::string JlaiEngine::obterAvatar() { return ThemeManager::aplicar(ColorToken::AI, "[ " + obterNome() + " ]"); }
std::string JlaiEngine::obterPrompt() { return ThemeManager::aplicar(ColorToken::AI, "jlsai> "); }

bool JlaiEngine::estaDisponivel()
{
    JlaiEnvironment env = JlaiLocator::obterAmbiente();
    return env.pythonDisponivel && env.scriptDisponivel;
}

int JlaiEngine::configurar()
{
    const auto env = JlaiLocator::obterAmbiente();
    if (!env.pythonDisponivel || !env.scriptDisponivel)
    {
        std::cerr << env.erro << "\n";
        return 1;
    }
    const auto result = ProcessRunner::executarInterativo(env.pythonExecutavel, {env.scriptPath.u8string(), "settings"});
    if (!result.erro.empty())
        std::cerr << result.erro << "\n";
    return result.iniciado && result.exitCode >= 0 ? result.exitCode : 1;
}

int JlaiEngine::executarComando(const std::vector<std::string>& argumentos)
{
    const auto env = JlaiLocator::obterAmbiente();
    if (!env.pythonDisponivel || !env.scriptDisponivel)
    {
        std::cerr << env.erro << "\n";
        return 1;
    }
    std::vector<std::string> args{env.scriptPath.u8string()};
    args.insert(args.end(), argumentos.begin(), argumentos.end());
    std::map<std::string, std::string> variables{
        {"PYTHONDONTWRITEBYTECODE", "1"},
        {"PYTHONIOENCODING", "utf-8"}, {"JLS_CONFIG_PATH", UserPaths::settings().u8string()},
        {"JLS_AI_CONVERSATION_ID", idConversaJlshell()}};
#ifdef _WIN32
    wchar_t executable[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (length > 0 && length < 32768)
        variables["JLS_EXECUTABLE"] = fs::path(executable).u8string();
#elif defined(__linux__)
    char executable[4096]{};
    const ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length > 0) variables["JLS_EXECUTABLE"] = std::string(executable, static_cast<size_t>(length));
#endif
    const auto result = ProcessRunner::executarInterativo(env.pythonExecutavel, args,
                                                         variables);
    if (!result.erro.empty()) std::cerr << result.erro << "\n";
    return result.iniciado && result.exitCode >= 0 ? result.exitCode : 1;
}

std::string JlaiEngine::obterVersaoInfo()
{
    JlaiEnvironment env = JlaiLocator::obterAmbiente();
    if (!env.pythonDisponivel || !env.scriptDisponivel)
    {
        return env.erro;
    }

    std::map<std::string, std::string> envVars;
    envVars["JLS_AI_ROOT"] = env.rootPath.string();
    envVars["PYTHONIOENCODING"] = "utf-8";
    envVars["PYTHONDONTWRITEBYTECODE"] = "1";
    envVars["JLS_CONFIG_PATH"] = UserPaths::settings().u8string();

    std::string cmd = env.pythonExecutavel + " \"" + env.scriptPath.string() + "\" --version";
    ProcessResult pRes = ProcessRunner::executar(cmd, "", envVars, 10000);

    if (pRes.exitCode != 0 || pRes.stdoutStr.empty())
    {
        return "JLS_AI: nao foi possivel consultar a versao. " + pRes.erro + pRes.stderrStr;
    }

    std::string out = pRes.stdoutStr;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
        out.pop_back();
    return out + "\nJLScript integration: OK";
}

std::string JlaiEngine::obterStatusInfo()
{
    return verificarStatus().resposta;
}

JlaiResponse JlaiEngine::verificarStatus()
{
    JlaiResponse response;
    response.exitCode = 1;
    const auto env = JlaiLocator::obterAmbiente();
    if (!env.pythonDisponivel || !env.scriptDisponivel)
    {
        response.resposta = env.erro + "\n";
        return response;
    }
    const auto result = ProcessRunner::executar(
        env.pythonExecutavel + " \"" + env.scriptPath.u8string() + "\" status", "",
        {{"PYTHONIOENCODING", "utf-8"}, {"JLS_CONFIG_PATH", UserPaths::settings().u8string()}}, 10000);
    response.sucesso = result.iniciado && result.exitCode == 0 && !result.stdoutStr.empty();
    response.exitCode = response.sucesso ? 0 : 1;
    response.resposta = response.sucesso ? result.stdoutStr
                                         : "JLS AI: verificacao falhou.\n" + result.stdoutStr + result.stderrStr + result.erro;
    return response;
}

JlaiResponse JlaiEngine::consultar(
    const std::string &pergunta,
    const std::string &contextoAdicional,
    bool debug)
{
    JlaiResponse response;
    if (pergunta.empty())
    {
        response.erroDetalhe = "Nenhuma pergunta foi informada para a JLS_AI.";
        response.exitCode = 1;
        return response;
    }

    JlaiEnvironment env = JlaiLocator::obterAmbiente();
    if (!env.pythonDisponivel || !env.scriptDisponivel)
    {
        response.sucesso = false;
        response.erroDetalhe = env.erro;
        response.exitCode = 1;
        return response;
    }

    std::string request = pergunta;
    if (!contextoAdicional.empty())
        request += "\n\nContexto do diagnostico:\n" + contextoAdicional;

    std::string perguntaUtf8 = garantirUtf8(request);
    std::string payload = "{\"type\": \"ask\", \"pergunta\": \"" + escaparJsonString(perguntaUtf8) +
                          "\", \"debug\": " + (debug ? "true" : "false") + "}";

    std::map<std::string, std::string> envVars;
    envVars["JLS_AI_ROOT"] = env.rootPath.string();
    envVars["JLS_AI_CONVERSATION_ID"] = idConversaJlshell();
    envVars["PYTHONIOENCODING"] = "utf-8";
    envVars["JLS_CONFIG_PATH"] = UserPaths::settings().u8string();
#ifdef _WIN32
    wchar_t executable[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (length > 0 && length < 32768)
        envVars["JLS_EXECUTABLE"] = fs::path(executable).u8string();
#elif defined(__linux__)
    char executable[4096]{};
    const ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length > 0)
        envVars["JLS_EXECUTABLE"] = std::string(executable, static_cast<size_t>(length));
#endif

    // Runtime input travels separately from the JSON answer and is read by the
    // native console owner, never by a Python process without an attached TTY.
    std::random_device random;
    std::string inputToken;
    const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < 16; ++i)
    {
        const unsigned byte = random() & 255;
        inputToken += hex[byte >> 4];
        inputToken += hex[byte & 15];
    }
    envVars["JLS_AI_INPUT_TOKEN"] = inputToken;

    int maxLoops = 5;
    while (maxLoops-- > 0)
    {
        std::string cmd = env.pythonExecutavel + " \"" + env.scriptPath.string() + "\" protocol \"" + codificarBase64(payload) + "\"";
        ProcessResult pRes = ProcessRunner::executar(cmd, "", envVars, 315000,
                                                     [](const std::string &prompt, bool password)
                                                     { return Console::entrada(prompt, password); });

        if (pRes.timedOut || pRes.stdoutStr.empty())
        {
            response.sucesso = false;
            response.exitCode = (pRes.exitCode != 0 ? pRes.exitCode : 1);
            std::string errDetalhe = pRes.stderrStr.empty() ? pRes.erro : pRes.stderrStr;
            if (errDetalhe.empty())
                errDetalhe = "Saida vazia recebida do processo Python.";

            response.erroDetalhe = "JLS_AI: erro ao iniciar\n\nPython: " + errDetalhe + "\nCódigo de saída: " + std::to_string(response.exitCode);
            return response;
        }

        try
        {
            Value jsonVal = jsonParsear(pRes.stdoutStr);
            if (jsonVal.tipo == ValueType::OBJECT && jsonVal.objeto)
            {
                if (jsonVal.objeto->existe("type"))
                {
                    std::string typeStr = jsonVal.objeto->obter("type").toString();
                    if (typeStr == "tool_call")
                    {
                        response.sucesso = false;
                        response.exitCode = 1;
                        response.erroDetalhe =
                            "JLS_AI: chamadas de ferramentas foram bloqueadas. "
                            "A primeira versao do agente apenas analisa arquivos .jls autorizados e propoe alteracoes.";
                        return response;
                    }
                    else if (typeStr == "response")
                    {
                        response.sucesso = jsonVal.objeto->existe("sucesso") ? jsonVal.objeto->obter("sucesso").verdadeiro() : true;
                        response.resposta = jsonVal.objeto->existe("resposta") ? jsonVal.objeto->obter("resposta").toString() : "";
                        response.erroDetalhe = jsonVal.objeto->existe("erro") ? jsonVal.objeto->obter("erro").toString() : "";
                        response.atividade = jsonVal.objeto->existe("activity") ? jsonVal.objeto->obter("activity").toString() : "";
                        response.debugDetalhe = jsonVal.objeto->existe("debug_text")
                                                    ? jsonVal.objeto->obter("debug_text").toString()
                                                    : (jsonVal.objeto->existe("debug") ? jsonVal.objeto->obter("debug").toJson() : "");
                        response.tipoResposta = jsonVal.objeto->existe("response_kind")
                                                    ? jsonVal.objeto->obter("response_kind").toString()
                                                    : "conversation";
                        response.comandoId = jsonVal.objeto->existe("command_id")
                                                 ? jsonVal.objeto->obter("command_id").toString()
                                                 : "";
                        response.comandoSucesso = jsonVal.objeto->existe("command_success")
                                                      ? jsonVal.objeto->obter("command_success").verdadeiro()
                                                      : response.sucesso;
                        response.exitCode = response.sucesso ? 0 : 1;
                        return response;
                    }
                }
            }
        }
        catch (...)
        {
            // Nao e JSON, trata como resposta direta em texto
        }

        response.sucesso = !pRes.stdoutStr.empty();
        response.resposta = pRes.stdoutStr;
        response.exitCode = 0;
        return response;
    }

    response.sucesso = false;
    response.erroDetalhe = "A JLS_AI excedeu o limite maximo de iteracoes de ferramentas.";
    response.exitCode = 1;
    return response;
}

JlaiResponse JlaiEngine::explicarUltimoErro()
{
    const std::string error = lerUltimoErroArquivo();
    if (error.empty())
    {
        JlaiResponse resposta;
        resposta.erroDetalhe = "Nenhum erro recente encontrado.";
        return resposta;
    }
    return consultar("Analise este erro recente do JLScript, explique a causa e forneca a solucao:", error);
}

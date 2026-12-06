#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct ExternalProcessResult
{
    bool iniciado = false;
    int exitCode = -1;
    bool timedOut = false;
    bool cancelled = false;
    bool outputTruncated = false;
    std::string stdoutText;
    std::string stderrText;
    std::string erro;
};

class ExternalProcess
{
public:
    static ExternalProcessResult executar(
        const std::string& executavel,
        const std::vector<std::string>& argumentos,
        std::uint32_t timeoutMs = 30000,
        const std::function<bool()>& cancelled = {});

    // Explicit shell syntax has different quoting rules from direct argv.
    static ExternalProcessResult executarShell(
        const std::string& comando,
        std::uint32_t timeoutMs = 30000,
        const std::function<bool()>& cancelled = {});

    // Inherit the terminal so interactive child programs can read input.
    static int interativo(const std::string& programa, const std::vector<std::string>& argumentos);
    static int interativoShell(const std::string& comando);

#ifdef _WIN32
    static std::wstring commandLineWindows(const std::string& program,const std::vector<std::string>& args);
#endif

    static std::string localizar(
        const std::vector<std::string>& nomes,
        const std::vector<std::string>& candidatosExtras = {});

private:
    static ExternalProcessResult capturar(
        const std::string& executavel,
        const std::vector<std::string>& argumentos,
        std::uint32_t timeoutMs,
        const std::function<bool()>& cancelled,
        bool shell);
};

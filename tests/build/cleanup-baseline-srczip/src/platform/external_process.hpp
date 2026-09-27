#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct ExternalProcessResult
{
    bool iniciado = false;
    int exitCode = -1;
    bool timedOut = false;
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
        std::uint32_t timeoutMs = 30000);

    static std::string localizar(
        const std::vector<std::string>& nomes,
        const std::vector<std::string>& candidatosExtras = {});
};

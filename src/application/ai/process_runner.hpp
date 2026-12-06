#pragma once

#include <string>
#include <vector>
#include <map>
#include <functional>

struct ProcessResult
{
    bool iniciado = false;
    int exitCode = -1;
    std::string stdoutStr;
    std::string stderrStr;
    bool timedOut = false;
    std::string erro;
};

class ProcessRunner
{
public:
    using InputHandler = std::function<std::string(const std::string&, bool)>;
    // Inherit the current console; arguments are never passed through a shell.
    static ProcessResult executarInterativo(const std::string &executavel,
                                            const std::vector<std::string> &argumentos,
                                            const std::map<std::string, std::string> &envVars = {});
    static ProcessResult executar(
        const std::string &comando,
        const std::string &diretorioTrabalho = "",
        const std::map<std::string, std::string> &envVars = {},
        unsigned int timeoutMs = 30000,
        InputHandler input = {});
};

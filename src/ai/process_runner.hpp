#pragma once

#include <string>
#include <vector>
#include <map>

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
    static ProcessResult executar(
        const std::string &comando,
        const std::string &diretorioTrabalho = "",
        const std::map<std::string, std::string> &envVars = {},
        unsigned int timeoutMs = 30000);
};

#pragma once

#include <filesystem>
#include <string>

struct JlaiEnvironment
{
    bool pythonDisponivel = false;
    std::string pythonExecutavel;
    bool scriptDisponivel = false;
    std::filesystem::path scriptPath;
    std::filesystem::path rootPath;
    std::string erro;
};

class JlaiLocator
{
public:
    static JlaiEnvironment obterAmbiente();
    static std::string encontrarPython();
    static std::filesystem::path encontrarScript();
};

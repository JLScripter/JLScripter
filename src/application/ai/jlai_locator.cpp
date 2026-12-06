#include "application/ai/jlai_locator.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace fs = std::filesystem;

namespace
{
    bool testarComando(const std::string &cmd)
    {
#ifdef _WIN32
        std::string exec = cmd + " -c \"import sys; sys.exit(0)\" >nul 2>&1";
#else
        std::string exec = cmd + " -c \"import sys; sys.exit(0)\" >/dev/null 2>&1";
#endif
        return std::system(exec.c_str()) == 0;
    }
}

std::string JlaiLocator::encontrarPython()
{
    static const std::string cache = []() -> std::string
    {
        std::vector<std::string> candidatos = {"python", "python3", "py"};
        for (const auto &c : candidatos)
        {
            if (testarComando(c))
                return c;
        }
        return "";
    }();
    return cache;
}

std::filesystem::path JlaiLocator::encontrarScript()
{
    if (const char *envPath = std::getenv("JLS_AI_PATH"))
    {
        const fs::path configured(envPath);
        if (fs::is_regular_file(configured))
            return configured;
    }
    if (const char *prefix = std::getenv("PREFIX"))
    {
        const fs::path termux = fs::path(prefix) / "opt" / "jlscript" / "JLS_AI" / "main.py";
        if (fs::is_regular_file(termux))
            return termux;
    }
#ifdef _WIN32
    wchar_t executable[MAX_PATH];
    if (GetModuleFileNameW(nullptr, executable, MAX_PATH) > 0)
    {
        for (fs::path dir = fs::path(executable).parent_path(); !dir.empty(); dir = dir.parent_path())
        {
            const fs::path candidate = dir / "JLS_AI" / "main.py";
            const fs::path installedCandidate = dir / "tools" / "JLS_AI" / "main.py";
            if (fs::is_regular_file(candidate)) return candidate;
            if (fs::is_regular_file(installedCandidate)) return installedCandidate;
            if (dir == dir.root_path())
                break;
        }
    }
#elif defined(__linux__)
    char executable[4096];
    const ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length > 0)
    {
        executable[length] = '\0';
        for (fs::path dir = fs::path(executable).parent_path(); !dir.empty(); dir = dir.parent_path())
        {
            const fs::path candidate = dir / "JLS_AI" / "main.py";
            const fs::path installedCandidate = dir / "tools" / "JLS_AI" / "main.py";
            if (fs::is_regular_file(candidate))
                return candidate;
            if (fs::is_regular_file(installedCandidate))
                return installedCandidate;
            if (dir == dir.root_path())
                break;
        }
    }
#elif defined(__APPLE__)
    uint32_t size=0;
    _NSGetExecutablePath(nullptr,&size);
    std::vector<char> executable(size);
    if (_NSGetExecutablePath(executable.data(),&size)==0)
    {
        for(fs::path dir=fs::weakly_canonical(executable.data()).parent_path();!dir.empty();dir=dir.parent_path())
        {
            for(const auto &candidate:{dir/"tools"/"JLS_AI"/"main.py",dir/"JLS_AI"/"main.py"})
                if(fs::is_regular_file(candidate))return candidate;
            if(dir==dir.root_path())break;
        }
    }
#endif
    for (fs::path dir = fs::current_path(); !dir.empty(); dir = dir.parent_path())
    {
        const fs::path candidate = dir / "JLS_AI" / "main.py";
        if (fs::is_regular_file(candidate))
            return candidate;
        if (dir == dir.root_path())
            break;
    }
    return {};
}

JlaiEnvironment JlaiLocator::obterAmbiente()
{
    JlaiEnvironment env;
    env.pythonExecutavel = encontrarPython();
    env.pythonDisponivel = !env.pythonExecutavel.empty();

    env.scriptPath = encontrarScript();
    env.scriptDisponivel = !env.scriptPath.empty();
    if (env.scriptDisponivel)
    {
        env.rootPath = env.scriptPath.parent_path().parent_path();
    }

    if (!env.pythonDisponivel)
    {
        env.erro = "JL011: Python nao encontrado\n\nA JLS_AI requer Python (python, python3 ou py) no PATH do sistema.";
    }
    else if (!env.scriptDisponivel)
    {
        env.erro = "JL012: JLS_AI nao encontrada\n\nO arquivo JLS_AI/main.py nao foi localizado no projeto ou instalacao.";
    }

    return env;
}

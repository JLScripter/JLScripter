#include "process_runner.hpp"

#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <processenv.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#endif

ProcessResult ProcessRunner::executar(
    const std::string &comando,
    const std::string &diretorioTrabalho,
    const std::map<std::string, std::string> &envVars,
    unsigned int timeoutMs)
{
    ProcessResult res;
#ifdef _WIN32
    SECURITY_ATTRIBUTES saAttr;
    saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
    saAttr.bInheritHandle = TRUE;
    saAttr.lpSecurityDescriptor = NULL;

    HANDLE hChildStdOutRead = NULL;
    HANDLE hChildStdOutWrite = NULL;
    HANDLE hChildStdErrRead = NULL;
    HANDLE hChildStdErrWrite = NULL;

    if (!CreatePipe(&hChildStdOutRead, &hChildStdOutWrite, &saAttr, 0) ||
        !SetHandleInformation(hChildStdOutRead, HANDLE_FLAG_INHERIT, 0))
    {
        res.erro = "Falha ao criar pipe de stdout.";
        return res;
    }

    if (!CreatePipe(&hChildStdErrRead, &hChildStdErrWrite, &saAttr, 0) ||
        !SetHandleInformation(hChildStdErrRead, HANDLE_FLAG_INHERIT, 0))
    {
        CloseHandle(hChildStdOutRead);
        CloseHandle(hChildStdOutWrite);
        res.erro = "Falha ao criar pipe de stderr.";
        return res;
    }

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(STARTUPINFOA));
    si.cb = sizeof(STARTUPINFOA);
    si.hStdError = hChildStdErrWrite;
    si.hStdOutput = hChildStdOutWrite;
    si.dwFlags |= STARTF_USESTDHANDLES;
    ZeroMemory(&pi, sizeof(PROCESS_INFORMATION));

    std::string envBlock;
    if (!envVars.empty())
    {
        // Pega bloco de ambiente atual e mescla com envVars
        char *curEnv = GetEnvironmentStringsA();
        if (curEnv)
        {
            char *ptr = curEnv;
            while (*ptr)
            {
                std::string line = ptr;
                ptr += line.size() + 1;
                size_t eq = line.find('=');
                if (eq != std::string::npos && eq > 0)
                {
                    std::string key = line.substr(0, eq);
                    if (envVars.find(key) == envVars.end())
                    {
                        envBlock += line;
                        envBlock.push_back('\0');
                    }
                }
            }
            FreeEnvironmentStringsA(curEnv);
        }
        for (const auto &kv : envVars)
        {
            envBlock += kv.first + "=" + kv.second;
            envBlock.push_back('\0');
        }
        envBlock.push_back('\0');
    }

    std::string cmdLine = "cmd.exe /c " + comando;
    LPSTR cmdCStr = const_cast<char *>(cmdLine.c_str());
    LPCSTR cwdPtr = diretorioTrabalho.empty() ? NULL : diretorioTrabalho.c_str();
    LPVOID envPtr = envBlock.empty() ? NULL : (LPVOID)envBlock.data();

    BOOL success = CreateProcessA(
        NULL,
        cmdCStr,
        NULL,
        NULL,
        TRUE,
        CREATE_NO_WINDOW,
        envPtr,
        cwdPtr,
        &si,
        &pi);

    CloseHandle(hChildStdOutWrite);
    CloseHandle(hChildStdErrWrite);

    if (!success)
    {
        CloseHandle(hChildStdOutRead);
        CloseHandle(hChildStdErrRead);
        res.erro = "Erro de criacao do processo. Codigo Windows: " + std::to_string(GetLastError());
        return res;
    }

    res.iniciado = true;

    // Leitura nao bloqueante / incremental de stdout e stderr
    auto lerPipe = [](HANDLE hPipe, std::string &out)
    {
        DWORD bytesAvail = 0;
        if (PeekNamedPipe(hPipe, NULL, 0, NULL, &bytesAvail, NULL) && bytesAvail > 0)
        {
            char buffer[1024];
            DWORD bytesRead = 0;
            if (ReadFile(hPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
            {
                buffer[bytesRead] = '\0';
                out.append(buffer, bytesRead);
            }
        }
    };

    auto inicio = std::chrono::steady_clock::now();
    bool rodando = true;
    while (rodando)
    {
        DWORD waitRes = WaitForSingleObject(pi.hProcess, 50);
        lerPipe(hChildStdOutRead, res.stdoutStr);
        lerPipe(hChildStdErrRead, res.stderrStr);

        if (waitRes == WAIT_OBJECT_0)
        {
            rodando = false;
        }
        else
        {
            auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - inicio)
                                 .count();
            if (timeoutMs > 0 && decorrido >= timeoutMs)
            {
                TerminateProcess(pi.hProcess, 124);
                res.timedOut = true;
                res.erro = "Processo excedeu o tempo limite (" + std::to_string(timeoutMs) + "ms).";
                rodando = false;
            }
        }
    }

    // Leitura final apos termino do processo
    char buffer[1024];
    DWORD bytesRead = 0;
    while (ReadFile(hChildStdOutRead, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
    {
        res.stdoutStr.append(buffer, bytesRead);
    }
    while (ReadFile(hChildStdErrRead, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
    {
        res.stderrStr.append(buffer, bytesRead);
    }

    DWORD exitCode = 0;
    if (GetExitCodeProcess(pi.hProcess, &exitCode))
    {
        res.exitCode = static_cast<int>(exitCode);
    }

    CloseHandle(hChildStdOutRead);
    CloseHandle(hChildStdErrRead);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

#else
    // Implementacao POSIX
    int outPipe[2], errPipe[2];
    if (pipe(outPipe) < 0 || pipe(errPipe) < 0)
    {
        res.erro = "Falha ao criar pipes no Linux.";
        return res;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        res.erro = "Falha no fork() do processo.";
        return res;
    }

    if (pid == 0)
    {
        // Processo filho
        dup2(outPipe[1], STDOUT_FILENO);
        dup2(errPipe[1], STDERR_FILENO);
        close(outPipe[0]);
        close(outPipe[1]);
        close(errPipe[0]);
        close(errPipe[1]);

        if (!diretorioTrabalho.empty())
        {
            chdir(diretorioTrabalho.c_str());
        }
        for (const auto &kv : envVars)
        {
            setenv(kv.first.c_str(), kv.second.c_str(), 1);
        }

        execl("/bin/sh", "sh", "-c", comando.c_str(), (char *)NULL);
        _exit(127);
    }

    close(outPipe[1]);
    close(errPipe[1]);
    res.iniciado = true;

    fcntl(outPipe[0], F_SETFL, O_NONBLOCK);
    fcntl(errPipe[0], F_SETFL, O_NONBLOCK);

    auto inicio = std::chrono::steady_clock::now();
    int status = 0;
    bool rodando = true;

    while (rodando)
    {
        pid_t r = waitpid(pid, &status, WNOHANG);
        char buffer[1024];
        ssize_t n;
        while ((n = read(outPipe[0], buffer, sizeof(buffer) - 1)) > 0)
        {
            res.stdoutStr.append(buffer, n);
        }
        while ((n = read(errPipe[0], buffer, sizeof(buffer) - 1)) > 0)
        {
            res.stderrStr.append(buffer, n);
        }

        if (r == pid)
        {
            rodando = false;
            if (WIFEXITED(status))
                res.exitCode = WEXITSTATUS(status);
            else
                res.exitCode = -1;
        }
        else
        {
            auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - inicio)
                                 .count();
            if (timeoutMs > 0 && decorrido >= timeoutMs)
            {
                kill(pid, SIGKILL);
                waitpid(pid, &status, 0);
                res.timedOut = true;
                res.erro = "Processo excedeu o tempo limite (" + std::to_string(timeoutMs) + "ms).";
                res.exitCode = 124;
                rodando = false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    close(outPipe[0]);
    close(errPipe[0]);
#endif

    return res;
}

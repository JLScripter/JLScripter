#include "application/ai/process_runner.hpp"

#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>
#include <cerrno>
#include <stdexcept>
#include <utility>
#include <algorithm>
#include "std/json/json_parser.hpp"
#include "runtime/core/object.hpp"

#ifdef _WIN32
#include <windows.h>
#include <processenv.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#endif

namespace
{
// The foreground Python child handles Ctrl+C. Its waiting parent must survive
// the same console event; a handler (not the inheritable ignore flag) is scoped
// to the interactive call and removed when control returns to JLShell.
class InteractiveControlGuard
{
public:
#ifdef _WIN32
    static BOOL WINAPI handle(DWORD event)
    { return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT; }
    InteractiveControlGuard() { SetConsoleCtrlHandler(handle, TRUE); }
    ~InteractiveControlGuard() { SetConsoleCtrlHandler(handle, FALSE); }
#else
    struct sigaction previous{};
    bool active = false;
    static void handle(int) {}
    InteractiveControlGuard() {
        struct sigaction action{};
        action.sa_handler = handle;
        sigemptyset(&action.sa_mask);
        active = sigaction(SIGINT, &action, &previous) == 0;
    }
    ~InteractiveControlGuard() { if (active) sigaction(SIGINT, &previous, nullptr); }
#endif
};
// Only nonce-bound stderr frames request input. stdout remains protocol JSON.
class InputRelay
{
public:
    InputRelay(const std::map<std::string, std::string>& env, ProcessRunner::InputHandler handler)
        : input(std::move(handler))
    {
        const auto token = env.find("JLS_AI_INPUT_TOKEN");
        if (input && token != env.end() && !token->second.empty())
            prefix = "\x1eJLS_INPUT " + token->second + " ";
    }
    bool active() const { return !prefix.empty(); }
    std::function<void(const std::string&)> write;
    std::chrono::steady_clock::duration waiting{};

    bool feed(const char* bytes, size_t count, std::string& output, std::string& error)
    {
        if (!active()) { output.append(bytes, count); return true; }
        buffer.append(bytes, count);
        try
        {
            while (!buffer.empty())
            {
                const auto start = buffer.find(prefix);
                if (start == std::string::npos)
                {
                    size_t keep = std::min(buffer.size(), prefix.size() - 1);
                    while (keep && prefix.compare(0, keep, buffer, buffer.size() - keep, keep) != 0) --keep;
                    output.append(buffer, 0, buffer.size() - keep);
                    buffer.erase(0, buffer.size() - keep);
                    break;
                }
                output.append(buffer, 0, start);
                buffer.erase(0, start);
                const auto end = buffer.find('\n');
                if (end == std::string::npos)
                {
                    if (buffer.size() > 65536) throw std::runtime_error("InputError: solicitação de entrada muito longa.");
                    break;
                }
                Value request = jsonParsear(buffer.substr(prefix.size(), end - prefix.size()));
                buffer.erase(0, end + 1);
                if (request.tipo != ValueType::OBJECT || !request.objeto ||
                    !request.objeto->existe("prompt") || !request.objeto->existe("password"))
                    throw std::runtime_error("InputError: solicitação de entrada inválida.");
                const Value prompt = request.objeto->obter("prompt"), password = request.objeto->obter("password");
                if (prompt.tipo != ValueType::STRING || prompt.texto.size() > 32768 || password.tipo != ValueType::BOOLEAN)
                    throw std::runtime_error("InputError: solicitação de entrada inválida.");
                const auto began = std::chrono::steady_clock::now();
                const std::string answer = input(prompt.texto, password.booleano);
                waiting += std::chrono::steady_clock::now() - began;
                if (answer.size() > 32768 || answer.find_first_of("\r\n") != std::string::npos || answer.find('\0') != std::string::npos)
                    throw std::runtime_error("InputError: a resposta deve ser uma única linha.");
                write(answer + "\n");
            }
            return true;
        }
        catch (const std::exception& failure) { error = failure.what(); return false; }
    }
    void finish(std::string& output) { output += buffer; buffer.clear(); }
private:
    std::string prefix, buffer;
    ProcessRunner::InputHandler input;
};
}

ProcessResult ProcessRunner::executarInterativo(const std::string &executavel,
                                               const std::vector<std::string> &argumentos,
                                               const std::map<std::string, std::string> &envVars)
{
    InteractiveControlGuard control;
    ProcessResult result;
#ifdef _WIN32
    auto wide = [](const std::string &text)
    {
        const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                               static_cast<int>(text.size()), nullptr, 0);
        std::wstring out(length > 0 ? length : 0, L'\0');
        if (length > 0)
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), length);
        return out;
    };
    auto quote = [](const std::wstring &text)
    {
        std::wstring out = L"\"";
        unsigned slashes = 0;
        for (wchar_t c : text)
        {
            if (c == L'\\') { ++slashes; continue; }
            out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
            slashes = 0;
            out += c;
        }
        out.append(slashes * 2, L'\\');
        return out + L'"';
    };
    std::wstring command = quote(wide(executavel));
    for (const auto &arg : argumentos) command += L" " + quote(wide(arg));
    // Preserve Unicode environment values and Windows drive-current-directory entries.
    std::vector<wchar_t> environment;
    if (!envVars.empty())
    {
        struct IgnoreCase {
            bool operator()(const std::wstring& a, const std::wstring& b) const {
                return CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
                    b.data(), static_cast<int>(b.size()), TRUE) == CSTR_LESS_THAN;
            }
        };
        std::map<std::wstring, std::wstring, IgnoreCase> entries;
        auto* inherited = GetEnvironmentStringsW();
        if (!inherited) { result.erro = "Falha ao ler o ambiente do processo."; return result; }
        for (auto* current = inherited; *current; )
        {
            const std::wstring entry(current);
            current += entry.size() + 1;
            const auto equal = entry.find(L'=', entry.front() == L'=' ? 1 : 0);
            if (equal != std::wstring::npos) entries[entry.substr(0, equal)] = entry.substr(equal + 1);
        }
        FreeEnvironmentStringsW(inherited);
        for (const auto& item : envVars) entries[wide(item.first)] = wide(item.second);
        for (const auto& item : entries)
        {
            const auto entry = item.first + L"=" + item.second;
            environment.insert(environment.end(), entry.begin(), entry.end());
            environment.push_back(L'\0');
        }
        environment.push_back(L'\0');
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE,
                        environment.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT,
                        environment.empty() ? nullptr : environment.data(), nullptr, &startup, &process))
    {
        result.erro = "Falha ao iniciar a interface no terminal. Codigo Windows: " + std::to_string(GetLastError());
        return result;
    }
    result.iniciado = true;
    const DWORD wait = WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    if (wait == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &code))
        result.exitCode = static_cast<int>(code);
    else
        result.erro = "Falha ao aguardar a interface no terminal.";
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
#else
    const pid_t pid = fork();
    if (pid == 0)
    {
        for (const auto& item : envVars) setenv(item.first.c_str(), item.second.c_str(), 1);
        std::vector<char *> argv{const_cast<char *>(executavel.c_str())};
        for (const auto &arg : argumentos) argv.push_back(const_cast<char *>(arg.c_str()));
        argv.push_back(nullptr);
        execvp(executavel.c_str(), argv.data());
        _exit(127);
    }
    if (pid < 0) { result.erro = "Falha ao iniciar a interface no terminal."; return result; }
    result.iniciado = true;
    int status = 0;
    pid_t waited;
    do { waited = waitpid(pid, &status, 0); } while (waited < 0 && errno == EINTR);
    if (waited == pid) result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    else result.erro = "Falha ao aguardar a interface no terminal.";
#endif
    return result;
}

ProcessResult ProcessRunner::executar(
    const std::string &comando,
    const std::string &diretorioTrabalho,
    const std::map<std::string, std::string> &envVars,
    unsigned int timeoutMs,
    InputHandler input)
{
    ProcessResult res;
    InputRelay relay(envVars, std::move(input));
#ifdef _WIN32
    SECURITY_ATTRIBUTES saAttr;
    saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
    saAttr.bInheritHandle = TRUE;
    saAttr.lpSecurityDescriptor = NULL;

    HANDLE hChildStdOutRead = NULL;
    HANDLE hChildStdOutWrite = NULL;
    HANDLE hChildStdErrRead = NULL;
    HANDLE hChildStdErrWrite = NULL;
    HANDLE hChildStdInRead = NULL;
    HANDLE hChildStdInWrite = NULL;
    HANDLE job = NULL;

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
    if (relay.active())
    {
        if (!CreatePipe(&hChildStdInRead, &hChildStdInWrite, &saAttr, 0) ||
            !SetHandleInformation(hChildStdInWrite, HANDLE_FLAG_INHERIT, 0))
        {
            if (hChildStdInRead) CloseHandle(hChildStdInRead);
            if (hChildStdInWrite) CloseHandle(hChildStdInWrite);
            CloseHandle(hChildStdOutRead); CloseHandle(hChildStdOutWrite);
            CloseHandle(hChildStdErrRead); CloseHandle(hChildStdErrWrite);
            res.erro = "Falha ao criar pipe de entrada.";
            return res;
        }
        si.hStdInput = hChildStdInRead;
        job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        {
            if (job) CloseHandle(job);
            CloseHandle(hChildStdInRead); CloseHandle(hChildStdInWrite);
            CloseHandle(hChildStdOutRead); CloseHandle(hChildStdOutWrite);
            CloseHandle(hChildStdErrRead); CloseHandle(hChildStdErrWrite);
            res.erro = "Falha ao preparar o processo interativo assistido.";
            return res;
        }
    }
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
        CREATE_NO_WINDOW | (relay.active() ? CREATE_SUSPENDED : 0),
        envPtr,
        cwdPtr,
        &si,
        &pi);

    CloseHandle(hChildStdOutWrite);
    CloseHandle(hChildStdErrWrite);
    if (hChildStdInRead) CloseHandle(hChildStdInRead);

    if (!success)
    {
        CloseHandle(hChildStdOutRead);
        CloseHandle(hChildStdErrRead);
        if (hChildStdInWrite) CloseHandle(hChildStdInWrite);
        if (job) CloseHandle(job);
        res.erro = "Erro de criacao do processo. Codigo Windows: " + std::to_string(GetLastError());
        return res;
    }

    res.iniciado = true;
    if (job && (!AssignProcessToJobObject(job, pi.hProcess) || ResumeThread(pi.hThread) == static_cast<DWORD>(-1)))
    {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(job); CloseHandle(hChildStdInWrite);
        CloseHandle(hChildStdOutRead); CloseHandle(hChildStdErrRead);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        res.erro = "Falha ao iniciar a execução assistida protegida.";
        return res;
    }
    relay.write = [hChildStdInWrite](const std::string& answer)
    {
        size_t offset = 0;
        while (offset < answer.size())
        {
            DWORD written = 0;
            if (!WriteFile(hChildStdInWrite, answer.data() + offset, static_cast<DWORD>(answer.size() - offset), &written, nullptr) || !written)
                throw std::runtime_error("InputError: não foi possível entregar a resposta ao programa.");
            offset += written;
        }
    };

    // Leitura nao bloqueante / incremental de stdout e stderr
    auto lerPipe = [&](HANDLE hPipe, std::string &out, bool stderrPipe)
    {
        DWORD bytesAvail = 0;
        if (PeekNamedPipe(hPipe, NULL, 0, NULL, &bytesAvail, NULL) && bytesAvail > 0)
        {
            char buffer[1024];
            DWORD bytesRead = 0;
            if (ReadFile(hPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
            {
                buffer[bytesRead] = '\0';
                if (stderrPipe) return relay.feed(buffer, bytesRead, out, res.erro);
                out.append(buffer, bytesRead);
            }
        }
        return true;
    };

    auto inicio = std::chrono::steady_clock::now();
    bool rodando = true;
    while (rodando)
    {
        DWORD waitRes = WaitForSingleObject(pi.hProcess, 50);
        lerPipe(hChildStdOutRead, res.stdoutStr, false);
        if (!lerPipe(hChildStdErrRead, res.stderrStr, true))
        {
            if (job) TerminateJobObject(job, 1);
            else TerminateProcess(pi.hProcess, 1);
            rodando = false;
            continue;
        }

        if (waitRes == WAIT_OBJECT_0)
        {
            rodando = false;
        }
        else
        {
            auto decorrido = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - inicio - relay.waiting)
                                 .count();
            if (timeoutMs > 0 && decorrido >= timeoutMs)
            {
                if (job) TerminateJobObject(job, 124);
                else TerminateProcess(pi.hProcess, 124);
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
        if (!relay.feed(buffer, bytesRead, res.stderrStr, res.erro)) break;
    }
    relay.finish(res.stderrStr);

    DWORD exitCode = 0;
    if (GetExitCodeProcess(pi.hProcess, &exitCode))
    {
        res.exitCode = static_cast<int>(exitCode);
    }

    CloseHandle(hChildStdOutRead);
    CloseHandle(hChildStdErrRead);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (hChildStdInWrite) CloseHandle(hChildStdInWrite);
    if (job) CloseHandle(job);

#else
    // Implementacao POSIX
    int outPipe[2], errPipe[2], inPipe[2]{-1, -1};
    if (pipe(outPipe) < 0 || pipe(errPipe) < 0)
    {
        res.erro = "Falha ao criar pipes no Linux.";
        return res;
    }
    if (relay.active() && pipe(inPipe) < 0)
    {
        close(outPipe[0]); close(outPipe[1]); close(errPipe[0]); close(errPipe[1]);
        res.erro = "Falha ao criar pipe de entrada.";
        return res;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        res.erro = "Falha no fork() do processo.";
        close(outPipe[0]); close(outPipe[1]); close(errPipe[0]); close(errPipe[1]);
        if (relay.active()) { close(inPipe[0]); close(inPipe[1]); }
        return res;
    }

    if (pid == 0)
    {
        // Processo filho
        if (relay.active())
        {
            setpgid(0, 0);
            dup2(inPipe[0], STDIN_FILENO);
            close(inPipe[0]); close(inPipe[1]);
        }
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
    if (relay.active()) { close(inPipe[0]); setpgid(pid, pid); }
    relay.write = [fd = inPipe[1]](const std::string& answer)
    {
        size_t offset = 0;
        while (offset < answer.size())
        {
            const auto written = write(fd, answer.data() + offset, answer.size() - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) throw std::runtime_error("InputError: falha ao entregar a resposta.");
            offset += static_cast<size_t>(written);
        }
    };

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
            if (!relay.feed(buffer, static_cast<size_t>(n), res.stderrStr, res.erro))
            {
                kill(relay.active() ? -pid : pid, SIGKILL);
                waitpid(pid, &status, 0);
                res.exitCode = 1;
                rodando = false;
                break;
            }
        }

        if (!rodando) break;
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
                                 std::chrono::steady_clock::now() - inicio - relay.waiting)
                                 .count();
            if (timeoutMs > 0 && decorrido >= timeoutMs)
            {
                kill(relay.active() ? -pid : pid, SIGKILL);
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
    if (relay.active()) close(inPipe[1]);
    relay.finish(res.stderrStr);
#endif

    return res;
}

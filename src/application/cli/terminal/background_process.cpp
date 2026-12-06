#include "application/cli/terminal/background_process.hpp"
#include "platform/external_process.hpp"

#include <filesystem>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

struct BackgroundProcess::Native
{
#ifdef _WIN32
    HANDLE job = nullptr;
    HANDLE process = nullptr;
    ~Native()
    {
        if (job) CloseHandle(job);
        if (process) CloseHandle(process);
    }
#else
    pid_t process = 0;
#endif
};

BackgroundProcess::BackgroundProcess(const std::string& executable, const std::vector<std::string>& arguments)
    : native(std::make_unique<Native>())
{
#ifdef _WIN32
    native->job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!native->job || !SetInformationJobObject(native->job, JobObjectExtendedLimitInformation, &limit, sizeof(limit)))
        throw std::runtime_error("Nao foi possivel isolar o processo em segundo plano.");
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const HANDLE null = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   &attributes, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (null == INVALID_HANDLE_VALUE) throw std::runtime_error("Nao foi possivel preparar a entrada do processo.");
    struct Close { HANDLE value; ~Close() { CloseHandle(value); } } close{null};
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = startup.hStdOutput = startup.hStdError = null;
    PROCESS_INFORMATION process{};
    const auto path = std::filesystem::u8path(executable).wstring();
    auto command = ExternalProcess::commandLineWindows(executable, arguments);
    if (!CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, TRUE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
        throw std::runtime_error("Nao foi possivel iniciar o processo em segundo plano.");
    native->process = process.hProcess;
    Close thread{process.hThread};
    if (!AssignProcessToJobObject(native->job, native->process) || ResumeThread(process.hThread) == static_cast<DWORD>(-1))
    {
        TerminateProcess(native->process, 1);
        WaitForSingleObject(native->process, INFINITE);
        throw std::runtime_error("Nao foi possivel preparar o processo em segundo plano.");
    }
#else
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(executable.c_str()));
    for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
    argv.push_back(nullptr);
    const int null = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null < 0) throw std::runtime_error("Nao foi possivel abrir /dev/null.");
    native->process = fork();
    if (native->process == 0)
    {
        if (setpgid(0, 0) || dup2(null, STDIN_FILENO) < 0 ||
            dup2(null, STDOUT_FILENO) < 0 || dup2(null, STDERR_FILENO) < 0) _exit(126);
        if (null > STDERR_FILENO) close(null);
        execv(executable.c_str(), argv.data());
        _exit(errno == ENOENT ? 127 : 126);
    }
    close(null);
    if (native->process < 0) throw std::runtime_error("Nao foi possivel criar o processo.");
    setpgid(native->process, native->process);
#endif
}

BackgroundProcess::~BackgroundProcess()
{
    try { stop(); } catch (const std::exception&) {}
}

std::optional<int> BackgroundProcess::poll(bool block)
{
    if (result) return result;
#ifdef _WIN32
    const auto waited = WaitForSingleObject(native->process, block ? INFINITE : 0);
    if (waited == WAIT_TIMEOUT) return {};
    DWORD code = 1;
    if (waited != WAIT_OBJECT_0 || !GetExitCodeProcess(native->process, &code))
        throw std::runtime_error("Nao foi possivel consultar o processo.");
    result = static_cast<int>(code);
#else
    int code = 0;
    pid_t pid;
    do { pid = waitpid(native->process, &code, block ? 0 : WNOHANG); } while (pid < 0 && errno == EINTR);
    if (pid == 0) return {};
    if (pid < 0) throw std::runtime_error("Nao foi possivel consultar o processo.");
    result = WIFEXITED(code) ? WEXITSTATUS(code) : WIFSIGNALED(code) ? 128 + WTERMSIG(code) : 1;
#endif
    return result;
}

std::optional<int> BackgroundProcess::status() { return poll(false); }

int BackgroundProcess::wait() { return poll(true).value(); }

void BackgroundProcess::stop()
{
    if (status()) return;
#ifdef _WIN32
    if (!TerminateJobObject(native->job, 130) && !status())
        throw std::runtime_error("Nao foi possivel cancelar o processo.");
#else
    if (kill(-native->process, SIGKILL) && errno != ESRCH)
        throw std::runtime_error("Nao foi possivel cancelar o processo.");
#endif
    wait();
}


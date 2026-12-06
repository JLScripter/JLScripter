#include "std/process/process_handle.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/value.hpp"
#include "runtime/time/time_runtime.hpp"
#include "diagnostics/runtime_error.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

#ifndef _WIN32
#include <cerrno>
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace
{
    [[noreturn]] void processError(const std::string &category, const std::string &message)
    {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, category + ": " + message, "process");
    }
}

#ifdef _WIN32
ProcessHandle::ProcessHandle(HANDLE processoNovo, DWORD pid)
    : NativeObject("processo"), processo(processoNovo), identificador(pid) {}
#else
ProcessHandle::ProcessHandle(pid_t pid)
    : NativeObject("processo"), identificador(pid) {}
#endif

ProcessHandle::~ProcessHandle() noexcept
{
    // The handle owns the child. Never let an OS cleanup error escape destruction.
    try
    {
        std::lock_guard<std::mutex> trava(mutex);
        encerrarSemTrava();
    }
    catch (...)
    {
#ifdef _WIN32
        if (processo) TerminateProcess(processo, 1);
#else
        if (!coletado && identificador > 0)
        {
            kill(identificador, SIGKILL);
            while (waitpid(identificador, &status, 0) < 0 && errno == EINTR) {}
        }
#endif
    }
#ifdef _WIN32
    if (processo) CloseHandle(processo);
    processo = nullptr;
#endif
}

bool ProcessHandle::ativoSemTrava() const
{
#ifdef _WIN32
    if (!processo) return false;
    const auto result = WaitForSingleObject(processo, 0);
    if (result == WAIT_FAILED) processError("ProcessWaitError", "falha ao consultar o processo.");
    return result == WAIT_TIMEOUT;
#else
    if (identificador <= 0 || coletado) return false;
    pid_t resultado;
    do { resultado = waitpid(identificador, &status, WNOHANG); } while (resultado < 0 && errno == EINTR);
    if (resultado == 0) return true;
    if (resultado == identificador) { coletado = true; statusConhecido = true; }
    else if (resultado < 0)
    {
        // Another reaper may have consumed this child. Do not later signal a
        // recycled PID in the destructor, or invent a successful exit code.
        if (errno == ECHILD) coletado = true;
        processError("ProcessWaitError", "falha ao consultar o processo filho.");
    }
    return false;
#endif
}

int ProcessHandle::esperarSemTrava(std::int64_t timeoutMs)
{
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    const auto available = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - started).count();
    if (timeoutMs > available)
        processError("ProcessArgumentError", "timeout excede o intervalo suportado pelo relogio.");
    while (ativoSemTrava())
    {
        if (TimeRuntime::paradaFoiSolicitada())
        {
            encerrarSemTrava();
            processError("ProcessCancelledError", "a espera e o processo filho foram cancelados.");
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count();
        if (timeoutMs >= 0 && elapsed >= timeoutMs)
            processError("ProcessTimeoutError", "o processo continua ativo apos " + std::to_string(timeoutMs) + " ms; use terminate()/encerrar() para encerra-lo.");
        const auto slice = timeoutMs < 0 ? std::int64_t{20} : std::min<std::int64_t>(20, timeoutMs - elapsed);
        std::this_thread::sleep_for(std::chrono::milliseconds(slice));
    }
#ifdef _WIN32
    if (!processo) processError("ProcessWaitError", "processo ja foi liberado.");
    DWORD codigo = 0;
    if (!GetExitCodeProcess(processo, &codigo)) processError("ProcessWaitError", "falha ao obter o codigo de saida.");
    return static_cast<int>(codigo);
#else
    if (identificador <= 0 || !coletado || !statusConhecido) processError("ProcessWaitError", "processo filho invalido ou sem codigo de saida disponivel.");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
#endif
}

void ProcessHandle::encerrarSemTrava()
{
#ifdef _WIN32
    if (processo && ativoSemTrava())
    {
        if (!TerminateProcess(processo, 1) && ativoSemTrava())
            processError("ProcessTerminateError", "nao foi possivel encerrar o processo.");
        if (WaitForSingleObject(processo, 5000) != WAIT_OBJECT_0)
            processError("ProcessTerminateError", "o sistema nao confirmou o encerramento.");
    }
#else
    if (ativoSemTrava())
    {
        if (kill(identificador, SIGTERM) != 0 && errno != ESRCH)
            processError("ProcessTerminateError", "nao foi possivel enviar SIGTERM.");
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (ativoSemTrava() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (coletado) return;
        if (kill(identificador, SIGKILL) != 0 && errno != ESRCH)
            processError("ProcessTerminateError", "nao foi possivel enviar SIGKILL.");
        pid_t result;
        do { result = waitpid(identificador, &status, 0); } while (result < 0 && errno == EINTR);
        if (result != identificador) processError("ProcessTerminateError", "nao foi possivel coletar o processo filho.");
        coletado = true;
        statusConhecido = true;
    }
#endif
}

bool ProcessHandle::possuiPropriedade(const std::string &nome) const
{
    return nome == "pid";
}

Value ProcessHandle::obterPropriedade(const std::string &nome) const
{
    if (nome == "pid") return Value::fromNumber(static_cast<double>(identificador));
    return NativeObject::obterPropriedade(nome);
}

bool ProcessHandle::possuiMetodo(const std::string &nome) const
{
    return nome == "ativo" || nome == "active" || nome == "esperar" || nome == "wait" ||
           nome == "encerrar" || nome == "terminate";
}

Value ProcessHandle::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    const bool wait = nome == "esperar" || nome == "wait";
    ModuleUtils::quantidade(argumentos, 0, wait ? 1 : 0, "process." + nome);
    std::int64_t timeoutMs = -1;
    if (wait && !argumentos.empty())
    {
        NativeValidation::parameter(argumentos[0], ParameterSpec("timeout", {ValueType::NUMBER, ValueType::DURATION}), "process.wait");
        timeoutMs = TimeRuntime::extrairDuracao(argumentos[0], "process.wait");
    }
    std::lock_guard<std::mutex> trava(mutex);
    if (nome == "ativo" || nome == "active") return Value::fromBoolean(ativoSemTrava());
    if (wait) return Value::fromNumber(esperarSemTrava(timeoutMs));
    if (nome == "encerrar" || nome == "terminate") { encerrarSemTrava(); return Value::null(); }
    return NativeObject::executarMetodo(nome, argumentos);
}

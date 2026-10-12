#include "std/process/process_handle.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/value.hpp"

#include <stdexcept>

#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifdef _WIN32
ProcessHandle::ProcessHandle(HANDLE processoNovo, DWORD pid)
    : NativeObject("processo"), processo(processoNovo), identificador(pid) {}
#else
ProcessHandle::ProcessHandle(pid_t pid)
    : NativeObject("processo"), identificador(pid) {}
#endif

ProcessHandle::~ProcessHandle()
{
    std::lock_guard<std::mutex> trava(mutex);
    if (ativoSemTrava()) encerrarSemTrava();
#ifdef _WIN32
    if (processo) CloseHandle(processo);
    processo = nullptr;
#else
    if (!coletado && identificador > 0) waitpid(identificador, &status, 0);
#endif
}

bool ProcessHandle::ativoSemTrava() const
{
#ifdef _WIN32
    if (!processo) return false;
    return WaitForSingleObject(processo, 0) == WAIT_TIMEOUT;
#else
    if (identificador <= 0 || coletado) return false;
    const pid_t resultado = waitpid(identificador, &status, WNOHANG);
    if (resultado == 0) return true;
    if (resultado == identificador) coletado = true;
    return false;
#endif
}

int ProcessHandle::esperarSemTrava()
{
#ifdef _WIN32
    if (!processo) throw std::runtime_error("#process: processo já foi liberado.");
    if (WaitForSingleObject(processo, INFINITE) != WAIT_OBJECT_0)
        throw std::runtime_error("#process.esperar falhou ao aguardar o processo.");
    DWORD codigo = 0;
    if (!GetExitCodeProcess(processo, &codigo)) throw std::runtime_error("#process.esperar falhou ao obter o código de saída.");
    return static_cast<int>(codigo);
#else
    if (identificador <= 0) throw std::runtime_error("#process: processo inválido.");
    if (!coletado)
    {
        if (waitpid(identificador, &status, 0) < 0) throw std::runtime_error("#process.esperar falhou.");
        coletado = true;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
#endif
}

void ProcessHandle::encerrarSemTrava()
{
#ifdef _WIN32
    if (processo && ativoSemTrava())
    {
        if (!TerminateProcess(processo, 1)) throw std::runtime_error("#process.encerrar falhou.");
        WaitForSingleObject(processo, 5000);
    }
#else
    if (ativoSemTrava())
    {
        if (kill(identificador, SIGTERM) != 0) throw std::runtime_error("#process.encerrar falhou.");
        waitpid(identificador, &status, 0);
        coletado = true;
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
    ModuleUtils::quantidade(argumentos, 0, 0, "process." + nome);
    std::lock_guard<std::mutex> trava(mutex);
    if (nome == "ativo" || nome == "active") return Value::fromBoolean(ativoSemTrava());
    if (nome == "esperar" || nome == "wait") return Value::fromNumber(esperarSemTrava());
    if (nome == "encerrar" || nome == "terminate") { encerrarSemTrava(); return Value::null(); }
    return NativeObject::executarMetodo(nome, argumentos);
}

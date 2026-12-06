#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <cstdint>
#include <mutex>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#endif

class ProcessHandle final : public NativeObject
{
public:
#ifdef _WIN32
    ProcessHandle(HANDLE processo, DWORD pid);
#else
    explicit ProcessHandle(pid_t pid);
#endif
    ~ProcessHandle() noexcept override;

    bool possuiPropriedade(const std::string &nome) const override;
    Value obterPropriedade(const std::string &nome) const override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

private:
    mutable std::mutex mutex;
#ifdef _WIN32
    HANDLE processo = nullptr;
    DWORD identificador = 0;
#else
    pid_t identificador = -1;
    mutable bool coletado = false;
    mutable bool statusConhecido = false;
    mutable int status = 0;
#endif

    bool ativoSemTrava() const;
    int esperarSemTrava(std::int64_t timeoutMs = -1);
    void encerrarSemTrava();
};

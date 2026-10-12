#pragma once

#include "std/thread/thread_module.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

class ThreadTask final : public NativeObject
{
public:
    explicit ThreadTask(ThreadModule::IsolatedCallback callback);
    ~ThreadTask() override;

    bool possuiPropriedade(const std::string &nome) const override;
    Value obterPropriedade(const std::string &nome) const override;
    bool possuiMetodo(const std::string &nome) const override;
    Value executarMetodo(const std::string &nome, const std::vector<Value> &argumentos) override;

    void iniciar();
    Value esperar();
    Value esperarPor(long long timeoutMs);

private:
    void iniciarInterno(bool rejeitarSeIniciada);
    ThreadModule::IsolatedCallback callback;
    std::thread worker;
    std::atomic<bool> iniciada{false};
    std::atomic<bool> ativa{false};
    std::atomic<bool> finalizada{false};
    std::mutex mutex;
    std::condition_variable condicao;
    Value resultado;
    std::exception_ptr falha;
};

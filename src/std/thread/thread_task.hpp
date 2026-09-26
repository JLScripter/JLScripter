#pragma once

#include "thread_module.hpp"
#include "../../runtime/native_object.hpp"
#include "../../runtime/value.hpp"

#include <atomic>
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

private:
    ThreadModule::IsolatedCallback callback;
    std::thread worker;
    std::atomic<bool> iniciada{false};
    std::atomic<bool> ativa{false};
    std::atomic<bool> finalizada{false};
    std::mutex mutex;
    Value resultado;
    std::exception_ptr falha;
};

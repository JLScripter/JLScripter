#include "thread_task.hpp"

#include "../common/module_utils.hpp"

#include <stdexcept>

ThreadTask::ThreadTask(ThreadModule::IsolatedCallback novoCallback)
    : NativeObject("thread.tarefa"), callback(std::move(novoCallback))
{
    if (!callback) throw std::runtime_error("#thread.criar exige callback válido.");
}

ThreadTask::~ThreadTask()
{
    if (worker.joinable()) worker.join();
}

void ThreadTask::iniciar()
{
    std::lock_guard<std::mutex> trava(mutex);
    if (iniciada.exchange(true)) throw std::runtime_error("#thread: a tarefa já foi iniciada.");
    ativa.store(true);
    worker = std::thread([this] {
        try { resultado = callback({}); }
        catch (...) { falha = std::current_exception(); }
        ativa.store(false);
        finalizada.store(true);
    });
}

Value ThreadTask::esperar()
{
    if (!iniciada.load()) iniciar();
    if (worker.joinable()) worker.join();
    if (falha) std::rethrow_exception(falha);
    return resultado;
}

bool ThreadTask::possuiPropriedade(const std::string &nome) const
{
    return nome == "ativa" || nome == "finalizada";
}

Value ThreadTask::obterPropriedade(const std::string &nome) const
{
    if (nome == "ativa") return Value::fromBoolean(ativa.load());
    if (nome == "finalizada") return Value::fromBoolean(finalizada.load());
    return NativeObject::obterPropriedade(nome);
}

bool ThreadTask::possuiMetodo(const std::string &nome) const
{
    return nome == "iniciar" || nome == "esperar";
}

Value ThreadTask::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    ModuleUtils::quantidade(argumentos, 0, 0, "thread." + nome);
    if (nome == "iniciar") { iniciar(); return Value::null(); }
    if (nome == "esperar") return esperar();
    return NativeObject::executarMetodo(nome, argumentos);
}

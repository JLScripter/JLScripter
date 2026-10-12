#include "std/thread/thread_task.hpp"

#include <cmath>

#include "std/common/module_utils.hpp"

#include <chrono>
#include <stdexcept>

ThreadTask::ThreadTask(ThreadModule::IsolatedCallback novoCallback)
    : NativeObject("thread.tarefa"), callback(std::move(novoCallback))
{
    if (!callback) throw std::runtime_error("#thread.criar exige callback válido.");
}

ThreadTask::~ThreadTask()
{
    // Nunca segure o mutex do estado enquanto aguarda a thread terminar.
    // O worker pode precisar desse mesmo mutex para publicar resultado/erro.
    if (worker.joinable()) worker.join();
}

void ThreadTask::iniciarInterno(bool rejeitarSeIniciada)
{
    std::lock_guard<std::mutex> trava(mutex);
    if (iniciada.exchange(true))
    {
        if (rejeitarSeIniciada) throw std::runtime_error("#thread: a tarefa já foi iniciada.");
        return;
    }
    ativa.store(true);
    worker = std::thread([this] {
        Value novoResultado;
        std::exception_ptr novaFalha;
        try { novoResultado = callback({}); }
        catch (...) { novaFalha = std::current_exception(); }

        {
            std::lock_guard<std::mutex> estadoLock(mutex);
            resultado = std::move(novoResultado);
            falha = novaFalha;
            ativa.store(false);
            finalizada.store(true);
        }
        condicao.notify_all();
    });
}

void ThreadTask::iniciar() { iniciarInterno(true); }

Value ThreadTask::esperar()
{
    iniciarInterno(false);
    {
        std::unique_lock<std::mutex> lock(mutex);
        condicao.wait(lock, [this] { return finalizada.load(); });
    }
    if (worker.joinable()) worker.join();

    std::lock_guard<std::mutex> lock(mutex);
    if (falha) std::rethrow_exception(falha);
    return resultado;
}

Value ThreadTask::esperarPor(long long timeoutMs)
{
    if (timeoutMs < 0)
        throw std::runtime_error("#thread.wait timeout nao pode ser negativo.");
    // Bound conversion to the clock's ticks and the wait_for deadline addition.
    const auto maximumMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::duration::max()).count() / 2;
    if (timeoutMs > maximumMs)
        throw std::runtime_error("ArgumentError: #thread.wait timeout excede o limite do relogio.");

    iniciarInterno(false);
    {
        std::unique_lock<std::mutex> lock(mutex);
        const bool terminou = condicao.wait_for(
            lock, std::chrono::milliseconds(timeoutMs),
            [this] { return finalizada.load(); });
        if (!terminou) return Value::fromBoolean(false);
    }
    if (worker.joinable()) worker.join();

    std::lock_guard<std::mutex> lock(mutex);
    if (falha) std::rethrow_exception(falha);
    return resultado;
}

bool ThreadTask::possuiPropriedade(const std::string &nome) const
{
    return nome == "ativa" || nome == "active" || nome == "finalizada" || nome == "finished";
}

Value ThreadTask::obterPropriedade(const std::string &nome) const
{
    if (nome == "ativa" || nome == "active") return Value::fromBoolean(ativa.load());
    if (nome == "finalizada" || nome == "finished") return Value::fromBoolean(finalizada.load());
    return NativeObject::obterPropriedade(nome);
}

bool ThreadTask::possuiMetodo(const std::string &nome) const
{
    return nome == "iniciar" || nome == "start" || nome == "esperar" || nome == "wait";
}

Value ThreadTask::executarMetodo(const std::string &nome, const std::vector<Value> &argumentos)
{
    if (nome == "iniciar" || nome == "start")
    {
        ModuleUtils::quantidade(argumentos, 0, 0, "thread." + nome);
        iniciar();
        return Value::null();
    }
    if (nome == "esperar" || nome == "wait")
    {
        ModuleUtils::quantidade(argumentos, 0, 1, "thread." + nome);
        if (argumentos.empty()) return esperar();

        const Value &timeout = argumentos.front();
        long long timeoutMs = 0;
        if (timeout.tipo == ValueType::DURATION) timeoutMs = timeout.duracaoMs;
        else if (timeout.tipo == ValueType::NUMBER)
        {
            if (!std::isfinite(timeout.numero) || timeout.numero < 0 ||
                static_cast<long double>(timeout.numero) >= 9223372036854775808.0L)
                throw std::runtime_error("ArgumentError: #thread.wait exige timeout finito, nao negativo e dentro do limite.");
            timeoutMs = static_cast<long long>(timeout.numero);
        }
        else throw std::runtime_error("#thread.wait espera duration ou number em milissegundos.");
        return esperarPor(timeoutMs);
    }
    return NativeObject::executarMetodo(nome, argumentos);
}

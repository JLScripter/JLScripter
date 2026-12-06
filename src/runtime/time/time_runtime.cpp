#include "runtime/time/time_runtime.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/function_spec.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <thread>
#include <cmath>
#include "diagnostics/runtime_error.hpp"

namespace
{
    auto deadline(std::int64_t milliseconds)
    {
        using Clock = std::chrono::steady_clock;
        const auto now = Clock::now();
        const auto available = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - now).count();
        if (milliseconds < 0 || milliseconds > available)
            throw JLRuntimeError(JLErrorCode::ARGUMENT, "Duracao fora do intervalo suportado pelo relogio.", "time");
        return now + std::chrono::milliseconds(milliseconds);
    }

    void sleepInterruptibly(std::chrono::steady_clock::duration duration)
    {
        // Poll the cooperative cancellation flag even when no timer is due soon.
        const auto slice = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::milliseconds(25));
        jls::cancellation::check();
            std::this_thread::sleep_for(std::min(duration, slice));
    }
}


TimerHandle::TimerHandle(std::uint64_t id)
    : NativeObject("timer"), identificador(id)
{
}

std::uint64_t TimerHandle::id() const { return identificador; }
void TimerHandle::cancelar() { cancelado.store(true); }
void TimerHandle::concluir() { concluido.store(true); }
bool TimerHandle::foiCancelado() const { return cancelado.load(); }
bool TimerHandle::ativo() const { return !cancelado.load() && !concluido.load(); }
bool TimerHandle::possuiMetodo(const std::string &name) const
{
    return name=="cancelar" || name=="cancel" || name=="ativo" || name=="active";
}
Value TimerHandle::executarMetodo(const std::string &name,const std::vector<Value> &arguments)
{
    NativeValidation::count(arguments.size(),0,0,"timer."+name);
    if(name=="ativo" || name=="active") return Value::fromBoolean(ativo());
    if(name=="cancelar" || name=="cancel") { cancelar(); return Value::null(); }
    return NativeObject::executarMetodo(name,arguments);
}

std::int64_t TimeRuntime::extrairDuracao(const Value &valor, const std::string &operacao)
{
    if (valor.tipo == ValueType::DURATION)
    {
        if (valor.duracaoMs<0)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,operacao+" exige duracao nao negativa.",operacao);
        return valor.duracaoMs;
    }
    // Compatibilidade: esperar(500) continua significando 500 ms.
    if (valor.tipo == ValueType::NUMBER)
    {
        if (!std::isfinite(valor.numero) || valor.numero < 0 ||
            static_cast<long double>(valor.numero) >= 9223372036854775808.0L)
            throw JLRuntimeError(JLErrorCode::ARGUMENT, operacao + " exige duracao finita, nao negativa e dentro do intervalo suportado.", operacao);
        return static_cast<std::int64_t>(valor.numero);
    }
    throw std::runtime_error(operacao + " espera uma duração, como 500 ms ou 2 segundos.");
}

std::shared_ptr<TimerHandle> TimeRuntime::agendar(
    std::int64_t milissegundos, bool repetitivo, Callback callback)
{
    if (milissegundos < 0)
        throw std::runtime_error("A duração do timer não pode ser negativa.");
    if (repetitivo && milissegundos == 0)
        throw std::runtime_error("tempo.cada()/time.every() exige intervalo maior que zero.");
    if (!callback)
        throw std::runtime_error("O timer exige uma função de callback.");

    const auto next = deadline(milissegundos);
    auto timer = std::make_shared<TimerHandle>(proximoId++);
    agendamentos.push_back({timer,
                            milissegundos,
                            repetitivo,
                            next,
                            std::move(callback)});
    return timer;
}

std::shared_ptr<TimerHandle> TimeRuntime::depois(std::int64_t milissegundos, Callback callback)
{
    return agendar(milissegundos, false, std::move(callback));
}

std::shared_ptr<TimerHandle> TimeRuntime::cada(std::int64_t milissegundos, Callback callback)
{
    return agendar(milissegundos, true, std::move(callback));
}

void TimeRuntime::removerCancelados()
{
    agendamentos.erase(
        std::remove_if(agendamentos.begin(), agendamentos.end(),
                       [](const Agendamento &item)
                       { return !item.timer || !item.timer->ativo(); }),
        agendamentos.end());
}

void TimeRuntime::executarVencidos()
{
    if (paradaSolicitada.load()) { cancelarTodos(); return; }
    const auto agora = std::chrono::steady_clock::now();
    struct Ready { std::shared_ptr<TimerHandle> timer; Callback callback; };
    std::vector<Ready> vencidos;
    struct DispatchGuard
    {
        std::unordered_set<std::uint64_t> &active;
        std::vector<Ready> &ready;
        ~DispatchGuard(){for(const auto &item:ready)active.erase(item.timer->id());}
    } guard{despachando,vencidos};
    for (auto &item : agendamentos)
    {
        if (!item.timer->ativo() || item.proximaExecucao > agora || despachando.count(item.timer->id()))
            continue;
        vencidos.push_back({item.timer,item.callback});
        despachando.insert(item.timer->id());
        if (item.repetitivo)
            item.proximaExecucao = deadline(item.intervaloMs);
        else
            item.timer->concluir();
    }

    for (const auto &ready : vencidos)
    {
        const auto &timer=ready.timer;
        if (timer->foiCancelado() || paradaSolicitada.load()) continue;
        // Timers únicos são marcados como concluídos antes da callback, mas a
        // callback ainda precisa executar uma vez.
        // O snapshot possui a callback: uma espera aninhada pode limpar ou
        // realocar agendamentos sem invalidar as entregas deste despacho.
        try
        {
            ready.callback();
        }
        catch (...)
        {
            cancelarTodos();
            throw;
        }
    }
    removerCancelados();
}

std::chrono::steady_clock::time_point TimeRuntime::proximoPrazo() const
{
    auto prazo = std::chrono::steady_clock::time_point::max();
    for (const auto &item : agendamentos)
        if (item.timer && item.timer->ativo() && !despachando.count(item.timer->id()))
            prazo = std::min(prazo, item.proximaExecucao);
    return prazo;
}

void TimeRuntime::esperar(std::int64_t milissegundos)
{
    jls::cancellation::check();
    if (milissegundos < 0)
        throw std::runtime_error("esperar()/wait() não aceita duração negativa.");
    const auto fim = deadline(milissegundos);
    while (!paradaSolicitada.load())
    {
        jls::cancellation::check();
        executarVencidos();
        const auto agora = std::chrono::steady_clock::now();
        if (agora >= fim)
            break;
        const auto despertar = std::min(fim, proximoPrazo());
        const auto restante = despertar - agora;
        if (restante > std::chrono::milliseconds(0))
            sleepInterruptibly(restante);
    }
    executarVencidos();
}

bool TimeRuntime::temTimersAtivos() const
{
    return std::any_of(agendamentos.begin(), agendamentos.end(),
                       [](const Agendamento &item)
                       { return item.timer && item.timer->ativo(); });
}

void TimeRuntime::aguardarTimers()
{
    while (temTimersAtivos() && !paradaSolicitada.load())
    {
        executarVencidos();
        if (!temTimersAtivos())
            break;
        const auto agora = std::chrono::steady_clock::now();
        const auto prazo = proximoPrazo();
        if (prazo > agora)
            sleepInterruptibly(prazo - agora);
    }
    if (paradaSolicitada.load())
        cancelarTodos();
}

void TimeRuntime::cancelarTodos()
{
    for (auto &item : agendamentos)
        if (item.timer)
            item.timer->cancelar();
    agendamentos.clear();
}


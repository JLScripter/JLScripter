#include "runtime/time/time_runtime.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <thread>

std::atomic<bool> TimeRuntime::paradaSolicitada{false};

TimerHandle::TimerHandle(std::uint64_t id)
    : NativeObject("timer"), identificador(id)
{
}

std::uint64_t TimerHandle::id() const { return identificador; }
void TimerHandle::cancelar() { cancelado.store(true); }
bool TimerHandle::ativo() const { return !cancelado.load(); }

std::int64_t TimeRuntime::extrairDuracao(const Value &valor, const std::string &operacao)
{
    if (valor.tipo == ValueType::DURATION)
        return valor.duracaoMs;
    // Compatibilidade: esperar(500) continua significando 500 ms.
    if (valor.tipo == ValueType::NUMBER)
    {
        if (valor.numero < 0)
            throw std::runtime_error(operacao + " não aceita duração negativa.");
        if (valor.numero > static_cast<double>(std::numeric_limits<std::int64_t>::max()))
            throw std::runtime_error(operacao + " recebeu uma duração grande demais.");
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

    auto timer = std::make_shared<TimerHandle>(proximoId++);
    agendamentos.push_back({timer,
                            milissegundos,
                            repetitivo,
                            std::chrono::steady_clock::now() + std::chrono::milliseconds(milissegundos),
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
    const auto agora = std::chrono::steady_clock::now();
    std::vector<std::shared_ptr<TimerHandle>> vencidos;
    for (auto &item : agendamentos)
    {
        if (!item.timer->ativo() || item.proximaExecucao > agora)
            continue;
        vencidos.push_back(item.timer);
        if (item.repetitivo)
            item.proximaExecucao = agora + std::chrono::milliseconds(item.intervaloMs);
        else
            item.timer->cancelar();
    }

    for (const auto &timer : vencidos)
    {
        auto item = std::find_if(agendamentos.begin(), agendamentos.end(),
                                 [&](const Agendamento &atual)
                                 { return atual.timer == timer; });
        // Timers únicos são marcados como concluídos antes da callback, mas a
        // callback ainda precisa executar uma vez.
        if (item == agendamentos.end())
            continue;
        // Copiar antes de executar: a callback pode agendar outro timer e
        // realocar o vetor, invalidando o iterador atual.
        const Callback callback = item->callback;
        try
        {
            callback();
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
        if (item.timer && item.timer->ativo())
            prazo = std::min(prazo, item.proximaExecucao);
    return prazo;
}

void TimeRuntime::esperar(std::int64_t milissegundos)
{
    if (milissegundos < 0)
        throw std::runtime_error("esperar()/wait() não aceita duração negativa.");
    const auto fim = std::chrono::steady_clock::now() + std::chrono::milliseconds(milissegundos);
    while (!paradaSolicitada.load())
    {
        executarVencidos();
        const auto agora = std::chrono::steady_clock::now();
        if (agora >= fim)
            break;
        const auto despertar = std::min(fim, proximoPrazo());
        const auto restante = despertar - agora;
        if (restante > std::chrono::milliseconds(0))
            std::this_thread::sleep_for(restante);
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
            std::this_thread::sleep_for(prazo - agora);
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

void TimeRuntime::solicitarParada() { paradaSolicitada.store(true); }
void TimeRuntime::limparParadaSolicitada() { paradaSolicitada.store(false); }
bool TimeRuntime::paradaFoiSolicitada() { return paradaSolicitada.load(); }

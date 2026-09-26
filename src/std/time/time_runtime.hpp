#pragma once

#include "../../runtime/native_object.hpp"
#include "../../runtime/value.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

class TimerHandle final : public NativeObject
{
public:
    explicit TimerHandle(std::uint64_t id);

    std::uint64_t id() const;
    void cancelar();
    bool ativo() const;

private:
    std::uint64_t identificador;
    std::atomic<bool> cancelado{false};
};

class TimeRuntime
{
public:
    using Callback = std::function<void()>;

    std::shared_ptr<TimerHandle> depois(std::int64_t milissegundos, Callback callback);
    std::shared_ptr<TimerHandle> cada(std::int64_t milissegundos, Callback callback);
    void esperar(std::int64_t milissegundos);
    void aguardarTimers();
    bool temTimersAtivos() const;
    void cancelarTodos();

    static std::int64_t extrairDuracao(const Value &valor, const std::string &operacao);
    static void solicitarParada();
    static void limparParadaSolicitada();
    static bool paradaFoiSolicitada();

private:
    struct Agendamento
    {
        std::shared_ptr<TimerHandle> timer;
        std::int64_t intervaloMs;
        bool repetitivo;
        std::chrono::steady_clock::time_point proximaExecucao;
        Callback callback;
    };

    std::vector<Agendamento> agendamentos;
    std::uint64_t proximoId = 1;

    std::shared_ptr<TimerHandle> agendar(std::int64_t milissegundos, bool repetitivo, Callback callback);
    void executarVencidos();
    void removerCancelados();
    std::chrono::steady_clock::time_point proximoPrazo() const;

    static std::atomic<bool> paradaSolicitada;
};

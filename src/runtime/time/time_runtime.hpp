#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include <unordered_set>

class TimerHandle final : public NativeObject
{
public:
    explicit TimerHandle(std::uint64_t id);

    std::uint64_t id() const;
    void cancelar();
    void concluir();
    bool foiCancelado() const;
    bool ativo() const;
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name,const std::vector<Value> &arguments) override;

private:
    std::uint64_t identificador;
    std::atomic<bool> cancelado{false};
    std::atomic<bool> concluido{false};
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
    static void solicitarParada() { paradaSolicitada.store(true); }
    static void limparParadaSolicitada() { paradaSolicitada.store(false); }
    static bool paradaFoiSolicitada() { return paradaSolicitada.load(); }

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
    std::unordered_set<std::uint64_t> despachando;
    std::uint64_t proximoId = 1;

    std::shared_ptr<TimerHandle> agendar(std::int64_t milissegundos, bool repetitivo, Callback callback);
    void executarVencidos();
    void removerCancelados();
    std::chrono::steady_clock::time_point proximoPrazo() const;

    inline static std::atomic<bool> paradaSolicitada{false};
};

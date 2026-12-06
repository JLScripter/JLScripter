#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#include <utility>

// Serializa trabalho destinado a uma parte do runtime que nao e thread-safe.
// A fila usa o mesmo padrao seguro estudado em condition variables:
// estado protegido pelo mutex + wait com predicado + notify_one/notify_all.
class RuntimeDispatcher final
{
public:
    using Task = std::function<void()>;

    RuntimeDispatcher() = default;
    ~RuntimeDispatcher() { parar(); }

    RuntimeDispatcher(const RuntimeDispatcher &) = delete;
    RuntimeDispatcher &operator=(const RuntimeDispatcher &) = delete;

    void publicar(Task tarefa)
    {
        if (!tarefa) throw std::runtime_error("RuntimeDispatcher recebeu tarefa invalida.");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (parando_) throw std::runtime_error("RuntimeDispatcher esta encerrando.");
            fila_.push_back(std::move(tarefa));
        }
        cv_.notify_one();
    }

    template <typename F>
    auto executar(F &&funcao) -> decltype(funcao())
    {
        using Result = decltype(funcao());
        auto promessa = std::make_shared<std::promise<Result>>();
        auto futuro = promessa->get_future();

        publicar([promessa, fn = std::forward<F>(funcao)]() mutable {
            try
            {
                if constexpr (std::is_void_v<Result>)
                {
                    fn();
                    promessa->set_value();
                }
                else
                {
                    promessa->set_value(fn());
                }
            }
            catch (...)
            {
                promessa->set_exception(std::current_exception());
            }
        });

        return futuro.get();
    }

    bool processarUma()
    {
        Task tarefa;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (fila_.empty()) return false;
            tarefa = std::move(fila_.front());
            fila_.pop_front();
        }
        tarefa();
        return true;
    }

    void esperarEProcessarUma()
    {
        Task tarefa;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return parando_ || !fila_.empty(); });
            if (fila_.empty()) return;
            tarefa = std::move(fila_.front());
            fila_.pop_front();
        }
        tarefa();
    }

    void processarPendentes()
    {
        while (processarUma()) {}
    }

    void descartarPendentes()
    {
        std::deque<Task> discarded;
        { std::lock_guard<std::mutex> lock(mutex_); discarded.swap(fila_); }
        // Release captured resources outside the mutex, without running callbacks.
    }

    void parar()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            parando_ = true;
        }
        cv_.notify_all();
    }

    bool parando() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return parando_;
    }

    std::size_t pendentes() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return fila_.size();
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Task> fila_;
    bool parando_ = false;
};

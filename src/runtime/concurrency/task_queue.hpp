#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

// Fila bloqueante pequena e reutilizavel. So deve ser usada onde houver
// realmente o padrao queue + mutex + condition_variable + shutdown.
template <typename T>
class TaskQueue final
{
public:
    explicit TaskQueue(std::size_t limite = 0) : limite_(limite) {}

    bool push(T valor)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (fechada_) return false;
            if (limite_ != 0 && fila_.size() >= limite_) return false;
            fila_.push_back(std::move(valor));
        }
        cv_.notify_one();
        return true;
    }

    std::optional<T> waitPop()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return fechada_ || !fila_.empty(); });
        if (fila_.empty()) return std::nullopt;
        T valor = std::move(fila_.front());
        fila_.pop_front();
        return valor;
    }

    void close()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            fechada_ = true;
        }
        cv_.notify_all();
    }

    std::size_t size() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return fila_.size();
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<T> fila_;
    std::size_t limite_ = 0;
    bool fechada_ = false;
};

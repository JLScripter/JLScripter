#pragma once

#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include <atomic>
#include <filesystem>
#include <future>

// Each GGUF descriptor owns at most one loopback server. Remote descriptors
// contain connection settings only. Conversation history belongs to a session.
class IaModel final : public NativeObject {
public:
    enum class Backend { Gguf, Ollama, Api };
    IaModel(Backend kind, const std::string &identifier);
    ~IaModel() override;
    void load(int context, int threads);
    void unload();
    Value request(const std::string &route, const Value &body, long timeout = 120000) const;
    Value models() const;
    const std::string &name() const { return model; }
    Backend backend() const { return kind; }

private:
    Backend kind;
    std::string model, endpoint, key;
    std::filesystem::path file;
    bool loopback = false;
    int loadedContext = 0, loadedThreads = 0;
    std::future<void> process;
    std::shared_ptr<std::atomic<bool>> stop;
};

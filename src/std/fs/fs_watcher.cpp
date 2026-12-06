#include "std/fs/fs_watcher.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/object.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/common/module_utils.hpp"
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
    struct Event {
        std::string type,
        path,
        previous;
    };
    struct State {
        std::atomic < bool > stopped {
            false
        },
        paused {
            false
        };
        std::mutex mutex;
        std::deque < Event > events;
        std::string error;
        std::shared_ptr < TimerHandle > timer;
        std::thread worker;
        #ifdef _WIN32
        HANDLE directory = INVALID_HANDLE_VALUE;
        OVERLAPPED overlap {
    };
    bool ioStarted = false;
    std::vector < unsigned char > buffer = std::vector < unsigned char >(64 * 1024);
    #endif
    void stop() {
        stopped = true;
        if (timer) timer->cancelar();
        #ifdef _WIN32
        if (directory != INVALID_HANDLE_VALUE) CancelIoEx(directory, nullptr);
        #endif
        if (worker.joinable()) worker.join();
        #ifdef _WIN32
        // stop() releases OS resources immediately, even while a cancelled
        // scheduler callback still retains this State until its next tick.
        if (ioStarted && directory != INVALID_HANDLE_VALUE) {
            DWORD ignored = 0;
            GetOverlappedResult(directory, & overlap, & ignored, TRUE);
        }
        if (overlap.hEvent) {
            CloseHandle(overlap.hEvent);
            overlap.hEvent = nullptr;
        }
        if (directory != INVALID_HANDLE_VALUE) {
            CloseHandle(directory);
            directory = INVALID_HANDLE_VALUE;
        }
        #endif
        std::lock_guard < std::mutex > lock(mutex);
        events.clear();
    }
    ~State() {
        stop();
    }
};
class FileWatcher final: public NativeObject {
    std::shared_ptr < State > state;
    public:
    explicit FileWatcher(std::shared_ptr < State > state): NativeObject("fs.watcher"),
    state(std::move(state)) {
}
bool possuiMetodo(const std::string & name) const override {
    return name == "parar" || name == "stop" || name == "pausar" || name == "pause" || name == "continuar" || name == "resume";
}
Value executarMetodo(const std::string & name, const std::vector < Value > & args) override {
    ModuleUtils::quantidade(args, 0, 0, "fs.watcher." + name);
    if (name == "parar" || name == "stop") {
        state->stop();
        return Value::null();
    }
    if (name == "pausar" || name == "pause") {
        state->paused = true;
        std::lock_guard < std::mutex > lock(state->mutex);
        state->events.clear();
        return Value::null();
    }
    if (name == "continuar" || name == "resume") {
        if (state->stopped) throw std::runtime_error("fs.watcher: watcher ja encerrado.");
        state->paused = false;
        return Value::null();
    }
    return NativeObject::executarMetodo(name, args);
}
};
}
Value FsWatcher::create(const std::string & text, Callback callback, TimeRuntime & time,
    bool recursive) {
    const auto root = jls::files::FileService::local().path(text);
    if (!std::filesystem::is_directory(root)) jls::files::error("FileTypeError",
        "Watch exige uma pasta existente.", "fs.observar", root);
    #ifdef _WIN32
    auto state = std::make_shared < State >();
    state->directory = CreateFileW(root.c_str(), FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (state->directory == INVALID_HANDLE_VALUE) jls::files::platform::openFailure("fs.observar",
        root);
    const auto base = std::filesystem::absolute(root).lexically_normal();
    state->overlap.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!state->overlap.hEvent) throw std::runtime_error("fs.observar: nao foi possivel criar evento de notificacao.");
    const auto flags = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
    // Arm synchronously so a write immediately after observar() is not lost.
    if (!ReadDirectoryChangesW(state->directory, state->buffer.data(),
        static_cast < DWORD >(state->buffer.size()), recursive, flags, nullptr, & state->overlap, nullptr)) {
        throw std::runtime_error("fs.observar: ReadDirectoryChangesW falhou.");
    }
    state->ioStarted = true;
    state->worker = std::thread([state = state.get(), base, recursive, flags] {
        auto & overlap = state->overlap; auto & buffer = state->buffer;
            std::string previous;
            while (!state->stopped) {
                const auto wait = WaitForSingleObject(overlap.hEvent, 50);
                if (wait == WAIT_TIMEOUT) continue;
                DWORD bytes = 0;
                if (wait != WAIT_OBJECT_0 ||!GetOverlappedResult(state->directory, & overlap,
                    & bytes, FALSE)) {
                    if (!state->stopped) {
                        std::lock_guard < std::mutex > lock(state->mutex); state->error = "Falha ao receber notificacoes de arquivo.";
                    }
                    break;
                }
                if (!bytes) {
                    std::lock_guard < std::mutex > lock(state->mutex); state->error = "Buffer de watch excedido; execute uma nova leitura do diretorio."; break;
                }
                for (DWORD offset = 0; offset < bytes;) {
                    const auto * notice = reinterpret_cast < const FILE_NOTIFY_INFORMATION * >(buffer.data() + offset);
                    const std::wstring name(notice->FileName,
                        notice->FileNameLength / sizeof(wchar_t));
                    const auto target =(base / name).lexically_normal();
                    if (jls::system::PermissionBroker::within(target, base)) {
                        Event event; event.path = target.u8string();
                        if (notice->Action == FILE_ACTION_RENAMED_OLD_NAME) previous = event.path;
                        else {
                            event.type = notice->Action == FILE_ACTION_ADDED?"criado": notice->Action == FILE_ACTION_REMOVED?"removido": notice->Action == FILE_ACTION_RENAMED_NEW_NAME?"renomeado": "alterado";
                            if (event.type == "renomeado") {
                                event.previous = previous; previous.clear();
                            }
                            std::lock_guard < std::mutex > lock(state->mutex);
                            if (!state->paused) {
                                if (state->events.size() >= 1024) {
                                    state->error = "Fila de watch excede 1024 eventos."; break;
                                }
                                state->events.push_back(std::move(event));
                            }
                        }
                    }
                    if (!notice->NextEntryOffset) break;
                    offset += notice->NextEntryOffset;
                }
                ResetEvent(overlap.hEvent);
                if (state->stopped) break;
                if (!ReadDirectoryChangesW(state->directory, buffer.data(),
                    static_cast < DWORD >(buffer.size()), recursive, flags, nullptr, & overlap, nullptr)) {
                    std::lock_guard < std::mutex > lock(state->mutex); state->error = "Nao foi possivel retomar o watch."; break;
                }
            }
            CancelIoEx(state->directory, & overlap);
            DWORD ignored = 0; GetOverlappedResult(state->directory, & overlap, & ignored, TRUE);
        });
    state->timer = time.cada(20, [state, callback = std::move(callback)] {
        std::deque < Event > events; std::string error; {
            std::lock_guard < std::mutex > lock(state->mutex); events.swap(state->events); error = state->error;
            }
            if (!error.empty()) {
                state->stop(); throw std::runtime_error("FileWatchError: " + error);
            }
            if (state->paused || state->stopped) return;
            for (const auto & event: events) {
                if (state->stopped || state->paused) break;
                auto result = std::make_shared < Object >(); result->definir("tipo",
                    Value::fromString(event.type));
                const std::string english = event.type == "criado"?"created": event.type == "removido"?"removed": event.type == "renomeado"?"renamed": "changed";
                result->definir("type", Value::fromString(english)); result->definir("caminho",
                    Value::fromString(event.path)); result->definir("path",
                    Value::fromString(event.path));
                const auto previous = event.previous.empty()?Value::null(): Value::fromString(event.previous);
                result->definir("anterior", previous);
                result->definir("previous", previous);
                callback({
                    Value::fromOwnedObject(result)
                    });
            }
        });
    return Value::fromNative(std::make_shared < FileWatcher >(state));
    #else
    (void) callback;
    (void) time;
    (void) recursive;
    throw std::runtime_error("fs.observar: o backend nativo desta versao requer Windows.");
    #endif
}

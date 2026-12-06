#pragma once
#include <any>
#include <functional>
#include <string>

namespace RuntimePreview
{
// Internal control flow, not a language error or a user-catchable exception.
struct ReloadRequested {};
struct Session { std::any presentation; };
inline thread_local Session* activeSession = nullptr;
enum class Action { Close, Reload, Reset };
struct HostState {
    std::function<void(Action)> controller;
    std::function<void()> service;
    std::string sourceFile;
    std::any savedPresentation;
};
inline HostState& host() { static thread_local HostState state;return state; }
inline bool isOpen() { return static_cast<bool>(host().controller); }
inline bool send(Action action) { if(!host().controller)return false;host().controller(action);return true; }
inline void reset() { host().savedPresentation.reset();if(activeSession)activeSession->presentation.reset();send(Action::Reset); }

// UI callbacks and console requests are dispatched on the interpreter's owner
// thread. Neither commands nor the editor create a second UI/runtime thread.
class Attachment
{
public:
    explicit Attachment(std::function<void(Action)> handler) : previous(std::move(host().controller)) { host().controller=std::move(handler); }
    ~Attachment() { host().controller=std::move(previous); }
private:
    std::function<void(Action)> previous;
};
class HostService
{
public:
    explicit HostService(std::function<void()> handler) : previous(std::move(host().service)) { host().service=std::move(handler); }
    ~HostService() { host().service=std::move(previous); }
private:
    std::function<void()> previous;
};
class FileSession
{
public:
    explicit FileSession(const std::string& file = "") : previous(activeSession) {
        if(!file.empty()) {
            if(host().sourceFile==file)state.presentation=host().savedPresentation;
            else host().savedPresentation.reset();
            host().sourceFile=file;
        }
        activeSession = &state;
    }
    ~FileSession() { host().savedPresentation=state.presentation;activeSession = previous; }
    FileSession(const FileSession&) = delete;
    FileSession& operator=(const FileSession&) = delete;
private:
    Session state;
    Session* previous;
};
inline Session* current() { return activeSession; }
}

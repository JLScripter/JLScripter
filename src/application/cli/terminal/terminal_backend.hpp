#pragma once

#include <memory>
#include <string>
#include <deque>
#include <atomic>

namespace jls::terminal
{
enum class Host { Stream, Win32Console, ConPTY, WindowsTerminal, VSCode, PosixVT };
enum class Key { Text, Enter, Backspace, Delete, Left, Right, WordLeft, WordRight,
                 Home, End, Up, Down, Tab, BackTab, Complete, Escape, Cancel, Eof,
                 Clear, Search, Paste, Resize, Idle };
struct InputEvent { Key key = Key::Text; std::string text; };
struct Capabilities
{
    Host host = Host::Stream;
    bool interactive = false;
    bool ansi = false;
    bool bracketedPaste = false;
    bool nativeScrollFollow = false;
    int columns = 80;
    std::string name() const;
};

// Incremental VT decoding is shared by POSIX terminals and Windows ConPTY.
// It never executes input, and bracketed paste is one inert editor event.
class VTInputDecoder
{
public:
    void feed(const std::string& bytes);
    void setLineFeedPaste(bool enabled) { lineFeedPaste=enabled; }
    bool next(InputEvent& event, bool escapeTimeout = false);
private:
    std::string pending;
    std::string paste;
    bool pasting = false;
    bool lineFeedPaste = false;
};

struct TerminalInputState
{
    VTInputDecoder decoder;
    std::deque<InputEvent> queue;
    char16_t surrogate = 0;
    std::atomic<bool> cancelRequested{false};
};

class TerminalBackend
{
public:
    virtual ~TerminalBackend() = default;
    virtual InputEvent read() = 0;
    virtual int columns() const = 0;
    virtual int rows() const {return 24;}
    virtual void followInput() = 0;
    virtual void activateInput() {}
    virtual void activateExecution() {}
    virtual bool hasPendingInput() const { return false; }
    virtual const Capabilities& capabilities() const = 0;
    static Capabilities detect();
    static std::unique_ptr<TerminalBackend> create(std::shared_ptr<TerminalInputState> state = {});
};
}

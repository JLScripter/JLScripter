#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <ostream>
#include <streambuf>

namespace jls::terminal
{
// Coordinates C++ program output and shell UI only while input is being edited.
// Raw program output remains unchanged outside that interval.
class TerminalOutput
{
public:
    TerminalOutput();
    ~TerminalOutput();
    TerminalOutput(const TerminalOutput&) = delete;
    TerminalOutput& operator=(const TerminalOutput&) = delete;
    std::ostream& direct() { return display; }
    std::recursive_mutex& mutex() { return lock; }
    void beginInput(std::function<void()> erase, std::function<void()> redraw);
    void endInput();
private:
    class Buffer;
    std::streambuf* originalOut;
    std::streambuf* originalErr;
    std::ostream display;
    std::recursive_mutex lock;
    bool editing = false;
    std::function<void()> eraseInput, redrawInput;
    std::unique_ptr<Buffer> outBuffer, errBuffer;
};
}

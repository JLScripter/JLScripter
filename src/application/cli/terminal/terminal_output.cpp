#include "application/cli/terminal/terminal_output.hpp"
#include <iostream>
#include <string>

namespace jls::terminal
{
    class TerminalOutput::Buffer final : public std::streambuf
    {
        TerminalOutput &owner;
        std::streambuf *target;
        std::string pending;
        void emit(bool flush)
        {
            const auto newline = pending.rfind('\n');
            const auto count = flush || pending.size() > 8192 ? pending.size() : newline == std::string::npos ? 0
                                                                                                              : newline + 1;
            if (!count)
                return;
            owner.eraseInput();
            target->sputn(pending.data(), static_cast<std::streamsize>(count));
            if (pending[count - 1] != '\n')
                target->sputc('\n');
            pending.erase(0, count);
            owner.redrawInput();
            target->pubsync();
        }

    public:
        Buffer(TerminalOutput &value, std::streambuf *stream) : owner(value), target(stream) {}
        std::streamsize xsputn(const char *data, std::streamsize count) override
        {
            std::lock_guard<std::recursive_mutex> guard(owner.lock);
            if (!owner.editing)
                return target->sputn(data, count);
            pending.append(data, static_cast<std::size_t>(count));
            emit(false);
            return count;
        }
        int_type overflow(int_type value) override
        {
            if (traits_type::eq_int_type(value, traits_type::eof()))
                return traits_type::not_eof(value);
            const char ch = traits_type::to_char_type(value);
            return xsputn(&ch, 1) == 1 ? value : traits_type::eof();
        }
        int sync() override
        {
            std::lock_guard<std::recursive_mutex> guard(owner.lock);
            if (owner.editing)
                emit(true);
            else if (!pending.empty())
            {
                target->sputn(pending.data(), static_cast<std::streamsize>(pending.size()));
                pending.clear();
            }
            return target->pubsync();
        }
    };
    TerminalOutput::TerminalOutput() : originalOut(std::cout.rdbuf()), originalErr(std::cerr.rdbuf()), display(originalOut),
                                       outBuffer(std::make_unique<Buffer>(*this, originalOut)), errBuffer(std::make_unique<Buffer>(*this, originalErr))
    {
        std::cout.rdbuf(outBuffer.get());
        std::cerr.rdbuf(errBuffer.get());
    }
    TerminalOutput::~TerminalOutput()
    {
        // Restoring rdbuf first keeps a concurrent producer from resolving the
        // console path through a buffer whose owner is already being freed.
        std::lock_guard<std::recursive_mutex> guard(lock);
        std::cout.rdbuf(originalOut);
        std::cerr.rdbuf(originalErr);
        endInput();
    }
    void TerminalOutput::beginInput(std::function<void()> erase, std::function<void()> redraw)
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        eraseInput = std::move(erase);
        redrawInput = std::move(redraw);
        editing = true;
    }
    void TerminalOutput::endInput()
    {
        std::lock_guard<std::recursive_mutex> guard(lock);
        // Flush while the display streams still target this buffer.
        if (std::cout.rdbuf() == outBuffer.get())
            outBuffer->pubsync();
        if (std::cerr.rdbuf() == errBuffer.get())
            errBuffer->pubsync();
        editing = false;
        eraseInput = {};
        redrawInput = {};
    }
}

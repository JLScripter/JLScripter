#include "application/cli/terminal/terminal_backend.hpp"
#include "application/cli/console_win32.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#endif

namespace jls::terminal
{
    std::string Capabilities::name() const
    {
        switch (host)
        {
        case Host::Win32Console:
            return "Windows Console";
        case Host::ConPTY:
            return "ConPTY/VT";
        case Host::WindowsTerminal:
            return "Windows Terminal/ConPTY";
        case Host::VSCode:
            return "VS Code/ConPTY";
        case Host::PosixVT:
            return "POSIX/VT";
        default:
            return "stream (redirecionado)";
        }
    }
    Capabilities TerminalBackend::detect()
    {
        Capabilities result;
        result.interactive = ConsoleWin32::stdinInterativo() && ConsoleWin32::stdoutInterativo();
        result.ansi = result.interactive && ConsoleWin32::suporteAnsi();
        result.columns = ConsoleWin32::obterLargura();
        if (!result.interactive)
            return result;
#ifdef _WIN32
        const char *program = std::getenv("TERM_PROGRAM");
        if (program && std::string(program) == "vscode")
            result.host = Host::VSCode;
        else if (std::getenv("WT_SESSION"))
            result.host = Host::WindowsTerminal;
        else if (std::getenv("ConEmuPID") || std::getenv("TERM"))
            result.host = Host::ConPTY;
        else if (result.ansi && GetConsoleWindow() && !IsWindowVisible(GetConsoleWindow()))
            result.host = Host::ConPTY;
        else
            result.host = Host::Win32Console;
        result.nativeScrollFollow = result.host == Host::Win32Console;
        result.bracketedPaste = result.ansi && result.host != Host::Win32Console;
#else
        result.host = Host::PosixVT;
        result.bracketedPaste = result.ansi;
#endif
        return result;
    }
    namespace
    {
#ifdef _WIN32
        std::atomic<TerminalInputState *> signalInput{nullptr};
        BOOL WINAPI shellControl(DWORD event)
        {
            if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
                return FALSE;
            if (auto *state = signalInput.load())
            {
                state->cancelRequested.store(true);
                return TRUE;
            }
            return FALSE;
        }
#endif
        class StreamBackend final : public TerminalBackend
        {
            Capabilities caps;
            bool enter = false;

        public:
            InputEvent read() override
            {
                if (enter)
                {
                    enter = false;
                    return {Key::Enter, {}};
                }
                std::string line;
                if (!std::getline(std::cin, line))
                    return {Key::Eof, {}};
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                enter = true;
                return {Key::Text, line};
            }
            int columns() const override { return caps.columns; }
            void followInput() override {}
            const Capabilities &capabilities() const override { return caps; }
        };

        class InteractiveBackend final : public TerminalBackend
        {
            Capabilities caps;
            std::shared_ptr<TerminalInputState> state;
            int lastColumns;
            int lastRows = 0;
#ifdef _WIN32
            HANDLE input = INVALID_HANDLE_VALUE;
            DWORD previous = 0;
            DWORD editingMode = 0;
            bool active = false;
            void nativeKeys()
            {
                INPUT_RECORD records[1];
                DWORD count = 0;
                auto &queue = state->queue;
                auto &surrogate = state->surrogate;
                if (!ReadConsoleInputW(input, records, 1, &count))
                {
                    if(GetLastError()==ERROR_OPERATION_ABORTED)return;
                    queue.push_back({Key::Eof, {}});
                    return;
                }
                std::string pasted;
                unsigned int down = 0;
                for (DWORD i = 0; i < count; ++i)
                    if (records[i].EventType == KEY_EVENT && records[i].Event.KeyEvent.bKeyDown)
                        ++down;
                const bool batchPaste = down > 1;
                for (DWORD i = 0; i < count; ++i)
                {
                    if (records[i].EventType == WINDOW_BUFFER_SIZE_EVENT)
                    {
                        queue.push_back({Key::Resize, {}});
                        continue;
                    }
                    if (records[i].EventType != KEY_EVENT)
                        continue;
                    const auto &key = records[i].Event.KeyEvent;
                    // Windows synthesizes supplementary Unicode via Alt-code
                    // release records. Ordinary key-up records remain ignored.
                    if (!key.bKeyDown && !(key.wVirtualKeyCode == VK_MENU && key.uChar.UnicodeChar))
                        continue;
                    const bool ctrl = (key.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
                    const bool shift = (key.dwControlKeyState & SHIFT_PRESSED) != 0;
                    Key code = Key::Text;
                    switch (key.wVirtualKeyCode)
                    {
                    case VK_LEFT:
                        code = ctrl ? Key::WordLeft : Key::Left;
                        break;
                    case VK_RIGHT:
                        code = ctrl ? Key::WordRight : Key::Right;
                        break;
                    case VK_HOME:
                        code = Key::Home;
                        break;
                    case VK_END:
                        code = Key::End;
                        break;
                    case VK_UP:
                        code = Key::Up;
                        break;
                    case VK_DOWN:
                        code = Key::Down;
                        break;
                    case VK_DELETE:
                        code = Key::Delete;
                        break;
                    case VK_BACK:
                        code = Key::Backspace;
                        break;
                    case VK_TAB:
                        code = shift ? Key::BackTab : Key::Tab;
                        break;
                    case VK_RETURN:
                        code = Key::Enter;
                        break;
                    case VK_ESCAPE:
                        code = Key::Escape;
                        break;
                    case VK_SPACE:
                        if (ctrl)
                            code = Key::Complete;
                        break;
                    default:
                        break;
                    }
                    const wchar_t ch = key.uChar.UnicodeChar;
                    if (caps.bracketedPaste)
                    {
                        // Read console records rather than blocking on ReadConsoleW
                        // when only a key-up/focus event made the handle ready.
                        if (!ch && !(ctrl && key.wVirtualKeyCode == VK_SPACE)) continue;
                        if (ch >= 0xD800 && ch <= 0xDBFF) { surrogate = ch; continue; }
                        wchar_t units[2] = {ch, 0}; int length = 1;
                        if (ch >= 0xDC00 && ch <= 0xDFFF)
                        {
                            if (!surrogate) continue;
                            units[0] = static_cast<wchar_t>(surrogate); units[1] = ch; length = 2;
                        }
                        surrogate = 0;
                        char bytes[8];
                        const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, units, length, bytes, 8, nullptr, nullptr);
                        for (WORD repeat = 0; size > 0 && repeat < std::min<WORD>(key.wRepeatCount, 1000); ++repeat)
                            state->decoder.feed(std::string(bytes, static_cast<std::size_t>(size)));
                        continue;
                    }
                    if (code == Key::Enter && ch == '\n')
                    {
                        queue.push_back({Key::Paste, "\n"});
                        continue;
                    }
                    if (ctrl && ch == 3)
                        code = Key::Cancel;
                    else if (ctrl && (ch == 4 || ch == 26))
                        code = Key::Eof;
                    else if (ctrl && ch == 12)
                        code = Key::Clear;
                    else if (ctrl && ch == 18)
                        code = Key::Search;
                    if (code != Key::Text)
                    {
                        if (!pasted.empty())
                        {
                            queue.push_back({Key::Paste, pasted});
                            pasted.clear();
                        }
                        // Multiple pasted lines are kept inert until a separate Enter.
                        if (batchPaste && code == Key::Enter)
                            pasted += '\n';
                        else
                            queue.push_back({code, {}});
                        continue;
                    }
                    if (ch < 32 || ch == 127)
                        continue;
                    wchar_t utf16[2] = {ch, 0};
                    int length = 1;
                    if (ch >= 0xD800 && ch <= 0xDBFF)
                    {
                        surrogate = ch;
                        continue;
                    }
                    if (ch >= 0xDC00 && ch <= 0xDFFF)
                    {
                        if (!surrogate)
                            continue;
                        utf16[0] = surrogate;
                        utf16[1] = ch;
                        length = 2;
                    }
                    surrogate = 0;
                    char utf8[8];
                    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, utf16, length, utf8, 8, nullptr, nullptr);
                    if (bytes <= 0)
                        continue;
                    for (WORD repeat = 0; repeat < std::min<WORD>(key.wRepeatCount, 1000); ++repeat)
                    {
                        if (batchPaste)
                            pasted.append(utf8, static_cast<std::size_t>(bytes));
                        else
                            queue.push_back({Key::Text, std::string(utf8, static_cast<std::size_t>(bytes))});
                    }
                }
                if (!pasted.empty())
                    queue.push_back({Key::Paste, std::move(pasted)});
            }
#else
            termios previous{};
            bool active = false;
#endif
        public:
            InteractiveBackend(Capabilities detected, std::shared_ptr<TerminalInputState> saved)
                : caps(detected), state(std::move(saved)), lastColumns(detected.columns)
            {
#ifdef _WIN32
                state->decoder.setLineFeedPaste(true);
                input = GetStdHandle(STD_INPUT_HANDLE);
                if (!GetConsoleMode(input, &previous))
                    throw std::runtime_error("Entrada interativa indisponivel.");
                DWORD mode = previous | ENABLE_EXTENDED_FLAGS;
                mode &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT | ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT);
                if (caps.bracketedPaste)
                {
                    mode |= ENABLE_VIRTUAL_TERMINAL_INPUT;
                    mode &= ~ENABLE_WINDOW_INPUT;
                }
                else
                {
                    mode &= ~ENABLE_VIRTUAL_TERMINAL_INPUT;
                    mode |= ENABLE_WINDOW_INPUT;
                }
                editingMode = mode;
                if (!SetConsoleMode(input, mode))
                    throw std::runtime_error("Nao foi possivel preparar entrada do JLShell.");
                active = true;
                signalInput.store(state.get());
                SetConsoleCtrlHandler(shellControl, TRUE);
#else
                if (tcgetattr(STDIN_FILENO, &previous) != 0)
                    throw std::runtime_error("Entrada interativa indisponivel.");
                auto raw = previous;
                raw.c_lflag &= ~(ICANON | ECHO | ISIG);
                raw.c_iflag &= ~(IXON | ICRNL);
                raw.c_cc[VMIN] = 1;
                raw.c_cc[VTIME] = 0;
                active = tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
                if (!active)
                    throw std::runtime_error("Nao foi possivel preparar entrada do JLShell.");
#endif
                if (caps.bracketedPaste)
                    std::cout << "\033[?2004h" << std::flush;
            }
            ~InteractiveBackend() override
            {
                if (caps.bracketedPaste)
                    std::cout << "\033[?2004l" << std::flush;
#ifdef _WIN32
                signalInput.store(nullptr);
                SetConsoleCtrlHandler(shellControl, FALSE);
                if (active)
                    SetConsoleMode(input, previous);
#else
                if (active)
                    tcsetattr(STDIN_FILENO, TCSANOW, &previous);
#endif
            }
            InputEvent read() override
            {
#ifdef _WIN32
                // Editing mode must be re-asserted per read: an executed program
                // (or any child process) can leave the console in line-input mode
                // and the shell would then appear to type without repainting.
                if (active)
                    SetConsoleMode(input, editingMode);
#endif
                auto &queue = state->queue;
                auto &decoder = state->decoder;
                for (;;)
                {
                    if (state->cancelRequested.exchange(false))
                        return {Key::Cancel, {}};
                    if (!queue.empty())
                    {
                        auto event = std::move(queue.front());
                        queue.pop_front();
                        return event;
                    }
                    InputEvent decoded;
                    if (decoder.next(decoded))
                        return decoded;
                    const int width = columns();
                    if (width != lastColumns || rows() != lastRows)
                    {
                        lastColumns = width;
                        lastRows = rows();
                        return {Key::Resize, {}};
                    }
#ifdef _WIN32
                    const DWORD ready = WaitForSingleObject(input, 80);
                    if (ready == WAIT_TIMEOUT)
                    {
                        if (decoder.next(decoded, true))
                            return decoded;
                        return {Key::Idle, {}};
                    }
                    if (ready != WAIT_OBJECT_0)
                        return {Key::Eof, {}};
                    nativeKeys();
#else
                    pollfd ready{STDIN_FILENO, POLLIN, 0};
                    const int available = poll(&ready, 1, 80);
                    if (available == 0)
                    {
                        if (decoder.next(decoded, true))
                            return decoded;
                        return {Key::Idle, {}};
                    }
                    if (available < 0)
                        continue;
                    char data[1];
                    const auto count = ::read(STDIN_FILENO, data, sizeof(data));
                    if (count <= 0)
                        return {Key::Eof, {}};
                    decoder.feed(std::string(data, static_cast<std::size_t>(count)));
#endif
                }
            }
            int columns() const override
            {
#ifndef _WIN32
                winsize size{};
                if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 10)
                    return size.ws_col;
#endif
                return ConsoleWin32::obterLargura();
            }
            void followInput() override
            {
#ifdef _WIN32
                if (!caps.nativeScrollFollow)
                    return; // ConPTY scrollback belongs to its host.
                CONSOLE_SCREEN_BUFFER_INFO info{};
                const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
                if (!GetConsoleScreenBufferInfo(output, &info))
                    return;
                if (info.dwCursorPosition.Y >= info.srWindow.Top && info.dwCursorPosition.Y <= info.srWindow.Bottom)
                    return;
                // Only a cursor BELOW the window needs scrolling. A cursor above
                // it means the console is parked below a huge scrollback (the
                // user is reading history); scrolling there on every keystroke
                // made the whole terminal jump up and the prompt scroll away.
                if (info.dwCursorPosition.Y < info.srWindow.Top)
                    return;
                // Keep one line of context above the cursor, as every other
                // modern shell host does for its bottom prompt.
                const SHORT height = info.srWindow.Bottom - info.srWindow.Top;
                SMALL_RECT area = info.srWindow;
                area.Top = std::max<SHORT>(0, info.dwCursorPosition.Y - height + 1);
                area.Bottom = area.Top + height;
                SetConsoleWindowInfo(output, TRUE, &area);
#endif
            }
            int rows() const override {return ConsoleWin32::obterAltura();}
            const Capabilities &capabilities() const override { return caps; }
            void activateInput() override
            {
#ifdef _WIN32
                if (active && !SetConsoleMode(input, editingMode))
                    throw std::runtime_error("Nao foi possivel restaurar entrada do JLShell.");
#else
                if (active)
                {
                    auto raw = previous;
                    raw.c_lflag &= ~(ICANON | ECHO | ISIG);
                    raw.c_iflag &= ~(IXON | ICRNL);
                    raw.c_cc[VMIN] = 1;
                    raw.c_cc[VTIME] = 0;
                    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
                }
#endif
            }
            void activateExecution() override
            {
#ifdef _WIN32
                // Only Ctrl+C changes while executing. Cooked line editing is
                // enabled by the actual input operation, not during every run:
                // otherwise fast input is preprocessed before the next prompt.
                if(active)SetConsoleMode(input,editingMode|ENABLE_PROCESSED_INPUT);
#else
                if(active) {
                    auto cooked=previous;cooked.c_lflag&=~(ICANON|ECHO);cooked.c_lflag|=ISIG;cooked.c_iflag&=~(IXON|ICRNL);
                    tcsetattr(STDIN_FILENO,TCSANOW,&cooked);
                }
#endif
            }
            bool hasPendingInput() const override
            {
                if (!state->queue.empty())
                    return true;
#ifdef _WIN32
                INPUT_RECORD record{}; DWORD count = 0;
                while (PeekConsoleInputW(input, &record, 1, &count) && count)
                {
                    if (record.EventType == WINDOW_BUFFER_SIZE_EVENT ||
                        (record.EventType == KEY_EVENT && (record.Event.KeyEvent.bKeyDown ||
                         (record.Event.KeyEvent.wVirtualKeyCode == VK_MENU && record.Event.KeyEvent.uChar.UnicodeChar)) &&
                         (record.Event.KeyEvent.uChar.UnicodeChar || record.Event.KeyEvent.wVirtualKeyCode == VK_SPACE ||
                          (!caps.bracketedPaste && record.Event.KeyEvent.wVirtualKeyCode >= VK_PRIOR)))) return true;
                    ReadConsoleInputW(input, &record, 1, &count);
                }
                return false;
#else
                pollfd ready{STDIN_FILENO, POLLIN, 0};
                return poll(&ready, 1, 0) > 0;
#endif
            }
        };
    }
    std::unique_ptr<TerminalBackend> TerminalBackend::create(std::shared_ptr<TerminalInputState> state)
    {
        auto caps = detect();
        if (!caps.interactive)
            return std::make_unique<StreamBackend>();
        if (!state)
            state = std::make_shared<TerminalInputState>();
        return std::make_unique<InteractiveBackend>(caps, std::move(state));
    }
}

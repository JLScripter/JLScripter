#include "application/cli/console_win32.hpp"
#include "runtime/io/standard_input.hpp"
#include "runtime/time/time_runtime.hpp"

#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <cstring>
#include <mutex>

#ifndef _WIN32
#include <unistd.h>
#include <sys/ioctl.h>
#include <termios.h>
#endif

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

namespace {
    DWORD g_originalOutMode = 0;
    DWORD g_originalInMode = 0;
    bool g_initialized = false;
    bool g_hasOriginalOutMode = false;
    bool g_hasOriginalInMode = false;
    UINT g_originalOutputCP = 0;
    UINT g_originalInputCP = 0;
    std::mutex g_readMutex;
    HANDLE g_readHandle = INVALID_HANDLE_VALUE;
    bool g_readCanceled = false;

    class ConsoleReadRegistration {
        public:
        explicit ConsoleReadRegistration(HANDLE input) {
            std::lock_guard < std::mutex > lock(g_readMutex);
            if (g_readHandle != INVALID_HANDLE_VALUE) throw std::runtime_error("Outra leitura de console esta ativa.");
            g_readHandle = input;
            g_readCanceled = false;
        }
        ~ConsoleReadRegistration() {
            std::lock_guard < std::mutex > lock(g_readMutex);
            g_readHandle = INVALID_HANDLE_VALUE;
        }
        bool canceled() const {
            std::lock_guard < std::mutex > lock(g_readMutex);
            return g_readCanceled;
        }
    };

    class ConsoleLineInputGuard {
        public:
        explicit ConsoleLineInputGuard(bool password, bool interruptible) {
            input = GetStdHandle(STD_INPUT_HANDLE);
            if (input == INVALID_HANDLE_VALUE ||!GetConsoleMode(input, & previous))
            return;
            // Redirected input must retain normal stream semantics.

            DWORD mode = previous | ENABLE_PROCESSED_INPUT | ENABLE_LINE_INPUT |
            ENABLE_ECHO_INPUT | ENABLE_EXTENDED_FLAGS;
            mode &= ~(ENABLE_QUICK_EDIT_MODE | ENABLE_VIRTUAL_TERMINAL_INPUT);
            if (password) mode &= ~ENABLE_ECHO_INPUT;
            if (interruptible)
                mode &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
            if (!SetConsoleMode(input, mode))
            throw std::runtime_error("Nao foi possivel preparar a entrada do terminal para confirmacao.");
            restore = true;
        }

        ~ConsoleLineInputGuard() {
            if (restore) SetConsoleMode(input, previous);
        }

        ConsoleLineInputGuard(const ConsoleLineInputGuard &) = delete;
        ConsoleLineInputGuard & operator =(const ConsoleLineInputGuard &) = delete;

        bool interativo() const {
            return restore;
        }
        HANDLE handle() const {
            return input;
        }

        private:
        HANDLE input = INVALID_HANDLE_VALUE;
        DWORD previous = 0;
        bool restore = false;
    };
}
#endif

std::vector < std::string > ConsoleWin32::argumentosUtf8(int argc, char * argv[]) {
    #ifdef _WIN32
    int wideCount = 0;
    wchar_t ** wideArguments = CommandLineToArgvW(GetCommandLineW(), & wideCount);
    if (wideArguments) {
        std::vector < std::string > result;
        result.reserve(wideCount > 1?static_cast < std::size_t >(wideCount - 1): 0);
        for (int index = 1; index < wideCount; ++index) {
            const int required = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                wideArguments[index], - 1,
                nullptr, 0, nullptr, nullptr);
            if (required <= 0) continue;
            std::string encoded(static_cast < std::size_t >(required), '\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wideArguments[index], - 1,
                encoded.data(), required, nullptr, nullptr);
            encoded.pop_back();
            result.push_back(std::move(encoded));
        }
        LocalFree(wideArguments);
        return result;
    }
    #endif
    std::vector < std::string > result;
    result.reserve(argc > 1?static_cast < std::size_t >(argc - 1): 0);
    for (int index = 1; index < argc; ++index) result.emplace_back(argv[index]);
    return result;
}

std::string ConsoleWin32::caminhoExecutavelUtf8(const char * fallback) {
#ifdef _WIN32
    std::vector<wchar_t> wide(MAX_PATH);
    for (;;) {
        const DWORD copied = GetModuleFileNameW(nullptr, wide.data(),
                                                 static_cast<DWORD>(wide.size()));
        if (copied == 0)
            break;
        if (copied < wide.size() - 1) {
            const int required = WideCharToMultiByte(
                CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
                static_cast<int>(copied), nullptr, 0, nullptr, nullptr);
            if (required <= 0)
                break;
            std::string result(static_cast<std::size_t>(required), '\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
                                    static_cast<int>(copied), result.data(),
                                    required, nullptr, nullptr))
                return result;
            break;
        }
        wide.resize(wide.size() * 2);
    }
#endif
    return fallback ? std::string(fallback) : std::string{};
}

void ConsoleWin32::inicializar() {
    #ifdef _WIN32
    if (g_initialized) return;

    g_originalOutputCP = GetConsoleOutputCP();
    g_originalInputCP = GetConsoleCP();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, & g_originalOutMode)) {
        g_hasOriginalOutMode = true;
        DWORD outMode = g_originalOutMode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(hOut, outMode);
    }

    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn != INVALID_HANDLE_VALUE && GetConsoleMode(hIn, & g_originalInMode)) {
        g_hasOriginalInMode = true;
        // Ordinary CLI prompts need processed carriage returns. The REPL
        // switches mode only while its _getwch-based line editor is active.
        configurarModoExecucao();
    }

    g_initialized = true;
    #endif
}

void ConsoleWin32::configurarModoRepl() {
    #ifdef _WIN32
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn == INVALID_HANDLE_VALUE) return;

    DWORD inMode = 0;
    if (GetConsoleMode(hIn, & inMode)) {
        // QuickEdit captura o processo em "Selecionar" e faz o REPL parecer
        // travado. ENABLE_EXTENDED_FLAGS e obrigatorio para alterarmos somente
        // essa opcao, preservando Ctrl+C, colagem e os demais modos do host.
        inMode |= ENABLE_EXTENDED_FLAGS;
        // O editor de linha trata Ctrl+C/Ctrl+L diretamente. Durante a
        // execução, configurarModoExecucao restaura ENABLE_PROCESSED_INPUT.
        inMode &= ~ENABLE_PROCESSED_INPUT;
        inMode &= ~ENABLE_QUICK_EDIT_MODE;
        SetConsoleMode(hIn, inMode);
    }
    #endif
}

void ConsoleWin32::configurarModoExecucao() {
    #ifdef _WIN32
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn == INVALID_HANDLE_VALUE) return;
    DWORD inMode = 0;
    if (GetConsoleMode(hIn, & inMode)) {
        inMode |= ENABLE_PROCESSED_INPUT;
        SetConsoleMode(hIn, inMode);
    }
    #endif
}

bool ConsoleWin32::lerLinha(std::string & linha, bool password) {
    if(jls::io::inputOverride)return static_cast<bool>(std::getline(*jls::io::inputOverride,linha));
    #ifdef _WIN32
    const char *bridge = std::getenv("JLS_BRIDGE_PIPE");
    const bool interruptible = bridge && *bridge;
    ConsoleLineInputGuard inputMode(password, interruptible);
    if (inputMode.interativo()) {
        ConsoleReadRegistration reading(inputMode.handle());
        // Read Unicode directly: CRT byte reads do not reliably preserve UTF-8
        // console answers (e.g. "não") even after SetConsoleCP(CP_UTF8).
        std::wstring wide;
        if (interruptible) {
            // Never start a cooked read in the bridged PTY: a stop request
            // must not depend on synthetic input or an outstanding console read.
            const auto echo = [&](const wchar_t *units, int length) {
                if (password) return;
                char bytes[8];
                const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                    units, length, bytes, sizeof(bytes), nullptr, nullptr);
                if (count > 0) std::cout.write(bytes, count).flush();
            };
            wchar_t high = 0;
            bool finished = false;
            while (!finished) {
                if (reading.canceled() || TimeRuntime::paradaFoiSolicitada()) return false;
                const DWORD ready = WaitForSingleObject(inputMode.handle(), 50);
                if (ready == WAIT_TIMEOUT) continue;
                if (ready != WAIT_OBJECT_0) return false;
                INPUT_RECORD record{};
                DWORD count = 0;
                if (!ReadConsoleInputW(inputMode.handle(), &record, 1, &count)) return false;
                if (reading.canceled() || TimeRuntime::paradaFoiSolicitada()) return false;
                if (!count || record.EventType != KEY_EVENT) continue;
                const auto &key = record.Event.KeyEvent;
                const wchar_t ch = key.uChar.UnicodeChar;
                if (!key.bKeyDown && !(key.wVirtualKeyCode == VK_MENU && ch)) continue;
                if (ch == 3) {
                    TimeRuntime::solicitarParada();
                    return false;
                }
                if (ch == 26 || ch == 4) return false;
                if (ch == L'\r' || ch == L'\n' || key.wVirtualKeyCode == VK_RETURN) {
                    if (!password) std::cout << '\n' << std::flush;
                    finished = true;
                    continue;
                }
                const WORD repeats = key.wRepeatCount ? key.wRepeatCount : 1;
                if (ch == L'\b' || key.wVirtualKeyCode == VK_BACK) {
                    high = 0;
                    for (WORD i = 0; i < repeats && !wide.empty(); ++i) {
                        const wchar_t last = wide.back();
                        wide.pop_back();
                        if (last >= 0xDC00 && last <= 0xDFFF && !wide.empty() &&
                            wide.back() >= 0xD800 && wide.back() <= 0xDBFF)
                            wide.pop_back();
                        if (!password) std::cout << "\b \b" << std::flush;
                    }
                    continue;
                }
                if (ch >= 0xD800 && ch <= 0xDBFF) { high = ch; continue; }
                wchar_t units[2] = {ch, 0};
                int length = 1;
                if (ch >= 0xDC00 && ch <= 0xDFFF) {
                    if (!high) continue;
                    units[0] = high;
                    units[1] = ch;
                    length = 2;
                }
                high = 0;
                if (ch < 32 || ch == 127) continue;
                for (WORD i = 0; i < repeats; ++i) {
                    wide.append(units, length);
                    echo(units, length);
                }
            }
            if (reading.canceled() || TimeRuntime::paradaFoiSolicitada()) return false;
        } else {
            wchar_t buffer[256];
            for (;;) {
                DWORD count = 0;
                if (!ReadConsoleW(inputMode.handle(), buffer, 256, & count, nullptr) || count == 0)
                return false;
                if (reading.canceled()) return false;
                wide.append(buffer, count);
                if (wide.front() == L'\x1a') return false;
                const auto end = wide.find_first_of(L"\r\n");
                if (end != std::wstring::npos) {
                    wide.resize(end);
                    break;
                }
            }
        }
        linha.clear();
        if (wide.empty()) return true;
        const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            wide.data(), static_cast < int >(wide.size()), nullptr, 0, nullptr, nullptr);
        if (size <= 0) throw std::runtime_error("Resposta invalida na entrada Unicode do terminal.");
        linha.resize(static_cast < std::size_t >(size));
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
            static_cast < int >(wide.size()), linha.data(), size, nullptr, nullptr))
        throw std::runtime_error("Nao foi possivel ler a resposta Unicode do terminal.");
        return true;
    }
    #else
    struct RestoreInput {
        termios previous {
    };
    bool active = false;
    ~RestoreInput() {
        if (active) tcsetattr(STDIN_FILENO, TCSANOW, & previous);
    }
}
inputMode;
if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, & inputMode.previous) == 0) {
    auto cooked = inputMode.previous;
    cooked.c_lflag |= ICANON | ISIG;
    if (password) cooked.c_lflag &= ~ECHO;
    else cooked.c_lflag |= ECHO;
    inputMode.active = tcsetattr(STDIN_FILENO, TCSANOW, & cooked) == 0;
}
#endif
return static_cast < bool >(std::getline(std::cin, linha));
}

void ConsoleWin32::interromperEntrada() {
    #ifdef _WIN32
    std::lock_guard < std::mutex > lock(g_readMutex);
    if (g_readHandle == INVALID_HANDLE_VALUE || g_readCanceled) return;
    // The bridged reader observes this flag on its bounded polling loop.
    g_readCanceled = true;
#endif
}

void ConsoleWin32::restaurar() {
    #ifdef _WIN32
    if (!g_initialized) return;
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE && g_hasOriginalOutMode)
    SetConsoleMode(hOut, g_originalOutMode);

    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn != INVALID_HANDLE_VALUE && g_hasOriginalInMode)
    SetConsoleMode(hIn, g_originalInMode);
    if (g_originalOutputCP) SetConsoleOutputCP(g_originalOutputCP);
    if (g_originalInputCP) SetConsoleCP(g_originalInputCP);
    g_initialized = false;
    #endif
}

bool ConsoleWin32::suporteAnsi() {
    #ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    if (!GetConsoleMode(hOut, & mode)) return false;
    return (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
    #else
    const char * term = std::getenv("TERM");
    return isatty(STDOUT_FILENO) && term && std::strcmp(term, "dumb") != 0;
    #endif
}

bool ConsoleWin32::stderrInterativo() {
    #ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    return GetConsoleMode(handle, & mode) != 0;
    #else
    return isatty(STDERR_FILENO) != 0;
    #endif
}

bool ConsoleWin32::stdinInterativo() {
    #ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    return GetConsoleMode(handle, & mode) != 0;
    #else
    return isatty(STDIN_FILENO) != 0;
    #endif
}

bool ConsoleWin32::stdoutInterativo() {
    #ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    return GetConsoleMode(handle, & mode) != 0;
    #else
    return isatty(STDOUT_FILENO) != 0;
    #endif
}

int ConsoleWin32::obterLargura() {
    #ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (GetConsoleScreenBufferInfo(hOut, & csbi)) {
            int largura = csbi.srWindow.Right - csbi.srWindow.Left + 1;
            if (largura > 10) return largura;
        }
    }
    #endif
    return 80;
}

int ConsoleWin32::obterAltura() {
    #ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (GetConsoleScreenBufferInfo(hOut, & csbi)) {
            int altura = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
            if (altura > 5) return altura;
        }
    }
    #endif
    return 25;
}

void ConsoleWin32::limparTelaAnsi(std::ostream & output) {
    // ED 2 clears the viewport; ED 3 also discards saved lines in the host
    // (VS Code/Windows Terminal). Neither operation resets the REPL context.
    output << "\033[2J\033[3J\033[H" << std::flush;
}

void ConsoleWin32::limparTela() {
    if (!stdoutInterativo()) return;
    if (suporteAnsi()) {
        limparTelaAnsi(std::cout);
        return;
    }
    #ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) {
        std::cout << "\033[2J\033[1;1H";
        return;
    }

    CONSOLE_SCREEN_BUFFER_INFO csbi;
    DWORD count;
    DWORD cellCount;
    COORD homeCoords = {
        0,
        0
    };

    if (!GetConsoleScreenBufferInfo(hOut, & csbi)) {
        std::cout << "\033[2J\033[1;1H";
        return;
    }

    cellCount = csbi.dwSize.X * csbi.dwSize.Y;
    FillConsoleOutputCharacter(hOut, (TCHAR) ' ', cellCount, homeCoords, & count);
    FillConsoleOutputAttribute(hOut, csbi.wAttributes, cellCount, homeCoords, & count);
    SetConsoleCursorPosition(hOut, homeCoords);
    #else
    std::cout << "\033[2J\033[1;1H";
    #endif
}

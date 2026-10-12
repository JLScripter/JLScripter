#include "application/cli/console_win32.hpp"

#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

namespace
{
DWORD g_originalOutMode = 0;
DWORD g_originalInMode = 0;
bool g_initialized = false;

class ConsoleLineInputGuard
{
public:
    ConsoleLineInputGuard()
    {
        input = GetStdHandle(STD_INPUT_HANDLE);
        if (input == INVALID_HANDLE_VALUE || !GetConsoleMode(input, &previous))
            return; // Redirected input must retain normal stream semantics.

        DWORD mode = previous | ENABLE_PROCESSED_INPUT | ENABLE_LINE_INPUT |
                     ENABLE_ECHO_INPUT | ENABLE_EXTENDED_FLAGS;
        mode &= ~(ENABLE_QUICK_EDIT_MODE | ENABLE_VIRTUAL_TERMINAL_INPUT);
        if (!SetConsoleMode(input, mode))
            throw std::runtime_error("Nao foi possivel preparar a entrada do terminal para confirmacao.");
        restore = true;
    }

    ~ConsoleLineInputGuard()
    {
        if (restore) SetConsoleMode(input, previous);
    }

    ConsoleLineInputGuard(const ConsoleLineInputGuard&) = delete;
    ConsoleLineInputGuard& operator=(const ConsoleLineInputGuard&) = delete;

    bool interativo() const { return restore; }
    HANDLE handle() const { return input; }

private:
    HANDLE input = INVALID_HANDLE_VALUE;
    DWORD previous = 0;
    bool restore = false;
};
}
#endif

std::vector<std::string> ConsoleWin32::argumentosUtf8(int argc, char* argv[])
{
#ifdef _WIN32
    int wideCount = 0;
    wchar_t** wideArguments = CommandLineToArgvW(GetCommandLineW(), &wideCount);
    if (wideArguments)
    {
        std::vector<std::string> result;
        result.reserve(wideCount > 1 ? static_cast<std::size_t>(wideCount - 1) : 0);
        for (int index = 1; index < wideCount; ++index)
        {
            const int required = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wideArguments[index], -1,
                                                     nullptr, 0, nullptr, nullptr);
            if (required <= 0) continue;
            std::string encoded(static_cast<std::size_t>(required), '\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wideArguments[index], -1,
                                encoded.data(), required, nullptr, nullptr);
            encoded.pop_back();
            result.push_back(std::move(encoded));
        }
        LocalFree(wideArguments);
        return result;
    }
#endif
    std::vector<std::string> result;
    result.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int index = 1; index < argc; ++index) result.emplace_back(argv[index]);
    return result;
}

void ConsoleWin32::inicializar()
{
#ifdef _WIN32
    if (g_initialized) return;

    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &g_originalOutMode))
    {
        DWORD outMode = g_originalOutMode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(hOut, outMode);
    }

    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn != INVALID_HANDLE_VALUE && GetConsoleMode(hIn, &g_originalInMode))
    {
        // Ordinary CLI prompts need processed carriage returns. The REPL
        // switches mode only while its _getwch-based line editor is active.
        configurarModoExecucao();
    }

    g_initialized = true;
#endif
}

void ConsoleWin32::configurarModoRepl()
{
#ifdef _WIN32
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn == INVALID_HANDLE_VALUE) return;

    DWORD inMode = 0;
    if (GetConsoleMode(hIn, &inMode))
    {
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

void ConsoleWin32::configurarModoExecucao()
{
#ifdef _WIN32
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn == INVALID_HANDLE_VALUE) return;
    DWORD inMode = 0;
    if (GetConsoleMode(hIn, &inMode))
    {
        inMode |= ENABLE_PROCESSED_INPUT;
        SetConsoleMode(hIn, inMode);
    }
#endif
}

bool ConsoleWin32::lerLinha(std::string& linha)
{
#ifdef _WIN32
    ConsoleLineInputGuard inputMode;
    if (inputMode.interativo())
    {
        // Read Unicode directly: CRT byte reads do not reliably preserve UTF-8
        // console answers (e.g. "não") even after SetConsoleCP(CP_UTF8).
        std::wstring wide;
        wchar_t buffer[256];
        for (;;)
        {
            DWORD count = 0;
            if (!ReadConsoleW(inputMode.handle(), buffer, 256, &count, nullptr) || count == 0)
                return false;
            wide.append(buffer, count);
            if (wide.front() == L'\x1a') return false;
            const auto end = wide.find_first_of(L"\r\n");
            if (end != std::wstring::npos)
            {
                wide.resize(end);
                break;
            }
        }
        linha.clear();
        if (wide.empty()) return true;
        const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        if (size <= 0) throw std::runtime_error("Resposta invalida na entrada Unicode do terminal.");
        linha.resize(static_cast<std::size_t>(size));
        if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
            static_cast<int>(wide.size()), linha.data(), size, nullptr, nullptr))
            throw std::runtime_error("Nao foi possivel ler a resposta Unicode do terminal.");
        return true;
    }
#endif
    return static_cast<bool>(std::getline(std::cin, linha));
}

void ConsoleWin32::restaurar()
{
#ifdef _WIN32
    if (!g_initialized) return;
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE && g_originalOutMode != 0)
        SetConsoleMode(hOut, g_originalOutMode);

    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (hIn != INVALID_HANDLE_VALUE && g_originalInMode != 0)
        SetConsoleMode(hIn, g_originalInMode);
#endif
}

bool ConsoleWin32::suporteAnsi()
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    if (!GetConsoleMode(hOut, &mode)) return false;
    return (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
    return true;
#endif
}

bool ConsoleWin32::stderrInterativo()
{
#ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    return GetConsoleMode(handle, &mode) != 0;
#else
    return true;
#endif
}

bool ConsoleWin32::stdinInterativo()
{
#ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    return GetConsoleMode(handle, &mode) != 0;
#else
    return true;
#endif
}

bool ConsoleWin32::stdoutInterativo()
{
#ifdef _WIN32
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    return GetConsoleMode(handle, &mode) != 0;
#else
    return true;
#endif
}

int ConsoleWin32::obterLargura()
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE)
    {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (GetConsoleScreenBufferInfo(hOut, &csbi))
        {
            int largura = csbi.srWindow.Right - csbi.srWindow.Left + 1;
            if (largura > 10) return largura;
        }
    }
#endif
    return 80;
}

int ConsoleWin32::obterAltura()
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE)
    {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (GetConsoleScreenBufferInfo(hOut, &csbi))
        {
            int altura = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
            if (altura > 5) return altura;
        }
    }
#endif
    return 25;
}

void ConsoleWin32::limparTela()
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE)
    {
        std::cout << "\033[2J\033[1;1H";
        return;
    }

    CONSOLE_SCREEN_BUFFER_INFO csbi;
    DWORD count;
    DWORD cellCount;
    COORD homeCoords = { 0, 0 };

    if (!GetConsoleScreenBufferInfo(hOut, &csbi))
    {
        std::cout << "\033[2J\033[1;1H";
        return;
    }

    cellCount = csbi.dwSize.X * csbi.dwSize.Y;
    FillConsoleOutputCharacter(hOut, (TCHAR)' ', cellCount, homeCoords, &count);
    FillConsoleOutputAttribute(hOut, csbi.wAttributes, cellCount, homeCoords, &count);
    SetConsoleCursorPosition(hOut, homeCoords);
#else
    std::cout << "\033[2J\033[1;1H";
#endif
}

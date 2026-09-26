#include "console_win32.hpp"

#include <iostream>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

namespace
{
DWORD g_originalOutMode = 0;
DWORD g_originalInMode = 0;
bool g_initialized = false;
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
        configurarModoRepl();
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

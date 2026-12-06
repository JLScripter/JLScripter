#include "std/console/console.hpp"

#include <iostream>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include "application/cli/console_win32.hpp"
#include "diagnostics/runtime_error.hpp"
#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
std::mutex inputMutex;

std::string editorInputRequest(const std::string &prompt, bool password)
{
    std::string escaped;
    const char hex[] = "0123456789abcdef";
    for (unsigned char c : prompt)
    {
        if (c == '\\' || c == '"') { escaped += '\\'; escaped += static_cast<char>(c); }
        else if (c < 0x20)
        {
            escaped += "\\u00";
            escaped += hex[c >> 4];
            escaped += hex[c & 15];
        }
        else escaped += static_cast<char>(c);
    }
    return "{\"prompt\":\"" + escaped + "\",\"password\":" + (password ? "true" : "false") + "}";
}
}

void Console::mostrar(
    std::string texto
)
{

    std::cout
        << texto
        << std::endl;

}





void Console::erro(
    std::string texto
)
{

    std::cerr
        << "[ERRO] "
        << texto
        << std::endl;

}





void Console::aviso(
    std::string texto
)
{

    std::cout
        << "[AVISO] "
        << texto
        << std::endl;

}





void Console::info(
    std::string texto
)
{

    std::cout
        << "[INFO] "
        << texto
        << std::endl;

}





std::string Console::entrada()
{
    return entrada("");
}





void Console::limpar()
{

#ifdef _WIN32

    system("cls");

#else

    system("clear");

#endif

}





void Console::esperar()
{

    std::this_thread::sleep_for(
        std::chrono::seconds(1)
    );

}

std::string Console::entrada(const std::string& prompt, bool password)
{
    std::lock_guard<std::mutex> guard(inputMutex);
    std::cout << prompt << std::flush;
    // Opt-in editor transport only. Ordinary terminals/pipes retain stdin/stdout.
    if (const char *token = std::getenv("JLS_EDITOR_INPUT_TOKEN"))
        if (*token != '\0')
            std::cerr << "\x1eJLS_INPUT " << token << " " << editorInputRequest(prompt, password) << "\n" << std::flush;
    std::string value;
    if (!ConsoleWin32::lerLinha(value, password))
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "InputError: a entrada foi encerrada sem uma resposta.", "console.input");
    return value;
}

void Console::sucesso(std::string texto)
{
    std::cout << "[OK] " << texto << std::endl;
}

void Console::definirTitulo(const std::string& texto)
{
#ifdef _WIN32
    SetConsoleTitleA(texto.c_str());
#else
    std::cout << "\033]0;" << texto << "\007";
#endif
}

void Console::esperarMs(int milissegundos)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(milissegundos));
}

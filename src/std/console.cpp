#include "console.hpp"

#include <iostream>
#include <cstdlib>
#include <thread>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif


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

    std::string valor;


    std::getline(
        std::cin,
        valor
    );


    return valor;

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

std::string Console::entrada(const std::string& prompt)
{
    std::cout << prompt << std::flush;
    return entrada();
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

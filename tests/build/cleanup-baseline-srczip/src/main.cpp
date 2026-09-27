#include "cli/jls_cli.hpp"
#include "cli/terminal.hpp"
#include "cli/console_win32.hpp"
#include "cli/theme/theme_manager.hpp"

#include <exception>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[])
{
    ConsoleWin32::inicializar();
    std::atexit(ConsoleWin32::restaurar);
    ThemeManager::inicializar();

    try
    {
        Terminal terminal;
        JlsCli cli(terminal);
        std::vector<std::string> argumentos;
        for (int i = 1; i < argc; ++i) argumentos.emplace_back(argv[i]);
        return cli.executar(argumentos);
    }
    catch (const std::exception& erro)
    {
        std::cerr << "\n[JLShell ERRO]\n----------------\n" << erro.what() << "\n";
        return 1;
    }
}

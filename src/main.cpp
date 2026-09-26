#include "cli/jls_cli.hpp"
#include "cli/console_win32.hpp"
#include "cli/theme/theme_manager.hpp"

#include <exception>
#include <cstdlib>
#include <iostream>

int main(int argc, char* argv[])
{
    ConsoleWin32::inicializar();
    std::atexit(ConsoleWin32::restaurar);
    ThemeManager::inicializar();

    try
    {
        JlsCli cli;
        return cli.run(argc, argv);
    }
    catch (const std::exception& erro)
    {
        std::cerr << "JLScript: falha interna: " << erro.what() << "\n";
        return 1;
    }
}

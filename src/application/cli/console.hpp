#ifndef TERMINAL_CONSOLE_HPP
#define TERMINAL_CONSOLE_HPP

#include <iostream>
#include <string>

#include "application/cli/theme/theme_manager.hpp"
#include "application/cli/console_win32.hpp"

class TerminalConsole
{
public:
    static void inicializar();
    static void cor(ColorToken token);
    static void reset();
    static void limpar();

    static int obterLargura();
    static int obterAltura();

    static void centralizar(const std::string& texto, ColorToken corToken = ColorToken::Title);
    static void caixa(const std::string& titulo, const std::string& conteudo,
                      ColorToken corBorda = ColorToken::Primary, std::ostream& output = std::cout);

    static void titulo(const std::string& texto);
    static void linha();
    static void sucesso(const std::string& texto);
    static void erro(const std::string& texto);
    static void aviso(const std::string& texto);
    static void info(const std::string& texto);
    static void banner();
    static void entrada(const std::string& texto);
    static void pausar();
};

#endif

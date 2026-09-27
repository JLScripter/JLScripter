#pragma once

#include <string>

class ConsoleWin32
{
public:
    static void inicializar();
    static void restaurar();
    static void configurarModoRepl();
    static bool suporteAnsi();
    static int obterLargura();
    static int obterAltura();
    static void limparTela();
};

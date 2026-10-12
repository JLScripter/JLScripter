#pragma once

#include <string>
#include <vector>

class ConsoleWin32
{
public:
    static void inicializar();
    static void restaurar();
    static void configurarModoRepl();
    static void configurarModoExecucao();
    // Cooked line input for prompts; restores the caller's REPL/host mode.
    static bool lerLinha(std::string& linha);
    static bool suporteAnsi();
    static bool stdinInterativo();
    static bool stdoutInterativo();
    static bool stderrInterativo();
    static int obterLargura();
    static int obterAltura();
    static void limparTela();
    static std::vector<std::string> argumentosUtf8(int argc, char* argv[]);
};

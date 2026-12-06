#pragma once

#include <string>
#include <vector>
#include <iosfwd>

class ConsoleWin32
{
public:
    static void inicializar();
    static void restaurar();
    static void configurarModoRepl();
    static void configurarModoExecucao();
    // Unicode prompt input; bridged PTY reads are interruptible.
    // Restores the caller's REPL/host mode.
    static bool lerLinha(std::string& linha, bool password = false);
    static void interromperEntrada();
    static bool suporteAnsi();
    static bool stdinInterativo();
    static bool stdoutInterativo();
    static bool stderrInterativo();
    static int obterLargura();
    static int obterAltura();
    static void limparTela();
    static void limparTelaAnsi(std::ostream& output);
    static std::vector<std::string> argumentosUtf8(int argc, char* argv[]);
    // Uses the Windows wide API so packaged executables work from paths with
    // accents and other non-ASCII characters before argv is inspected.
    static std::string caminhoExecutavelUtf8(const char* fallback);
};

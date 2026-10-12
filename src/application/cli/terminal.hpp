#ifndef TERMINAL_HPP
#define TERMINAL_HPP

#include <string>
#include <vector>

#include "runtime/execution/execution_engine.hpp"
#include "tooling/package/package.hpp"
#include "application/ai/jlai_engine.hpp"
#include "application/cli/repl_history.hpp"

#define JLS_NAME "JLScripter"
#include "jls_version.hpp"

class Terminal
{
private:
    ExecutionEngine executionEngine;

    bool debugMode = false;
    bool jlaiMode = false;
    std::vector<std::string> historico;
    ReplHistory persistentHistory;

    void banner();
    void ajuda();
    void versao();
    void info();
    void mostrarHistorico();
    void limpar();
    void carregarArquivo(const std::string& caminho);
    void debug();
    bool comando(const std::string& linha);
    int executarLinha(const std::string& codigo, const std::string& arquivo = "", bool exibirResultado = false);
    std::string lerLinhaComNavegacao(const std::string& prompt);
    std::string autoCompletar(const std::string& parcial);

public:
    Terminal();
    void iniciar();
    int executarArquivo(const std::string& caminho);
};

#endif

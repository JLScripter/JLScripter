#ifndef TERMINAL_HPP
#define TERMINAL_HPP

#include <string>
#include <vector>

#include "../interpreter/interpreter.hpp"
#include "../package/package.hpp"
#include "../ai/jlai_engine.hpp"

#define JLS_NAME "JLScripter"
#include "jls_version.hpp"

class Terminal
{
private:
    Interpreter interpretador;
    PackageManager package;

    bool debugMode = false;
    bool jlaiMode = false;
    std::vector<std::string> historico;

    void banner();
    void ajuda();
    void versao();
    void info();
    void mostrarHistorico();
    void limpar();
    void carregarArquivo(const std::string& caminho);
    void debug();
    bool comando(const std::string& linha);
    bool executarLinha(const std::string& codigo, const std::string& arquivo = "");
    std::string lerLinhaComNavegacao(const std::string& prompt);
    std::string autoCompletar(const std::string& parcial);

public:
    Terminal();
    void iniciar();
    bool executarArquivo(const std::string& caminho);
};

#endif

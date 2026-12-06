#include "application/cli/jls_cli.hpp"
#include "application/cli/console.hpp"

#include <iostream>

void JlsCli::ajuda() const
{
    std::cout << "JLScript\n\nUso: jls <comando> [opcoes]\n"
              << "     jls <arquivo.jls> [-- argumentos]\n"
              << "     jls (abre o JLShell)\n\nComandos:\n";
    const_cast<JlsCli*>(this)->criarRoteador().writeHelp(std::cout, "", "jls ");
    std::cout << "\nOpcoes: --help, --version, --no-color, --verbose\n"
              << "Use jls <comando> --help para ajuda especifica.\n";
}

void JlsCli::ajudaComando(const std::string &comando) const
{
    if (!const_cast<JlsCli*>(this)->criarRoteador().writeHelp(std::cout, comando, "jls "))
        std::cout << "Comando/categoria nao encontrado: " << comando << '\n';

}

void JlsCli::ajudaDev() const
{
    std::cout << "\n";
    TerminalConsole::caixa("jls dev - PIPELINE DE DESENVOLVIMENTO",
                           "O jls.exe e sempre gerado pelo CMake a partir do estado atual de src/.\n"
                           "Nenhuma copia manual da linguagem: src/ e a fonte de verdade.\n\n"
                           "  jls dev                    Reconstroi, valida runtime/IA/extensao e sincroniza\n"
                           "  jls dev build              Igual a 'jls dev' (padrao)\n"
                           "  jls dev watch              Observa src/, include/ e a versao; ao\n"
                           "                             alterar, reconstroi, testa e reinicia\n"
                           "  jls dev clean              Remove build/ e faz um build limpo do zero\n"
                           "  jls dev status             Mostra versao, raiz, build e sincronizacao\n\n"
                           "A sincronizacao atualiza a raiz e a instalacao local somente depois\n"
                           "que a compilacao e todos os testes forem aprovados.\n\n"
                           "Requisitos: CMake, compilador C++17 e a pasta de desenvolvimento\n"
                           "(CMakeLists.txt + src/). O executavel em execucao nunca e alterado:\n"
                           "a troca ocorre ao encerrar a sessao atual.",
                           ColorToken::Primary);
    std::cout << "\n";
}

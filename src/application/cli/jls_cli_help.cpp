#include "application/cli/jls_cli.hpp"
#include "application/cli/console.hpp"

#include <iostream>

void JlsCli::ajuda() const
{
    std::cout << "JLScript\n\n"
              << "Uso:\n"
              << "  jls\n"
              << "  jls <arquivo.jls> [-- argumentos]\n"
              << "  jls <comando> [opcoes]\n\n"
              << "Comandos:\n"
              << "  run              Executa um arquivo JLScript\n"
              << "  preview          Abre o Device Preview\n"
              << "  targets          Lista targets e status reais\n"
              << "  build            Compila para executavel nativo\n"
              << "  compile          Gera bytecode JLScript\n"
              << "  verify-bytecode  Valida bytecode JLScript\n"
              << "  test             Executa testes do projeto\n"
              << "  fmt              Formata codigo sem remover comentarios\n"
              << "  lint             Analisa sintaxe e diagnosticos\n"
              << "  install          Instala pacotes/providers do projeto\n"
              << "  uninstall        Remove pacote com confirmacao\n"
              << "  update           Atualiza dependencias do projeto\n"
              << "  list, packages   Lista pacotes instalados\n"
              << "  search, info     Consulta o registry de pacotes\n"
              << "  self-update      Atualiza a linguagem JLScript\n"
              << "  repl             Abre o terminal interativo\n"
              << "  config           Configura a CLI e a JLS AI\n"
              << "  new, create, init Cria ou inicializa projeto\n"
              << "  clean            Remove intermediarios de build\n"
              << "  ai               Abre ou consulta a JLS AI\n"
              << "  doctor           Verifica core e toolchains\n"
              << "  dev              Ferramentas do checkout de desenvolvimento\n\n"
              << "  language         Cria e executa linguagens do #compiler\n"
              << "  selfhost         Status e testes do self-hosting\n\n"
              << "Opcoes globais:\n"
              << "  -h, --help       Mostra esta ajuda\n"
              << "  -v, --version    Mostra a versao\n"
              << "  --no-color       Desativa cores ANSI\n"
              << "  --verbose        Mostra diagnostico interno da CLI\n\n"
              << "Use 'jls <comando> --help' para ajuda especifica.\n";
}

void JlsCli::ajudaComando(const std::string &comando) const
{
    if (comando == "run")
    {
        std::cout << "jls run\n\nUso:\n  jls run <arquivo.jls> [--time] [-- argumentos]\n\n"
                  << "Executa source JLScript com o runtime oficial. Tudo depois de -- e entregue ao programa.\n\n"
                  << "Exemplos:\n  jls run app.jls\n  jls run app.jls -- --porta 3000\n";
        return;
    }
    if (comando == "build")
    {
        std::cout << "jls build\n\nUso:\n  jls build [arquivo.jls] --target windows [--release|--debug]\n"
                  << "  jls build <arquivo.jls> [--release|--debug] [-o <arquivo.exe>]\n\n"
                  << "Opcoes:\n  --release          Otimizacao de release (padrao)\n"
                  << "  --debug            Sem otimizacao e com simbolos de debug\n"
                  << "  -t, --target       Target do aplicativo (windows funcional)\n"
                  << "  --verbose          Detalha arquivos do pacote\n"
                  << "  -o, --output       Caminho do executavel no compilador legado\n\n"
                  << "Com target, usa jls.project quando presente e grava em dist/<target>/<app>/.\n";
        return;
    }
    if (comando == "test")
        std::cout << "jls test\n\nUso:\n  jls test\n\nDescobre e executa tests/**/*.test.jls que importam #test.\n";
    else if (comando == "fmt")
        std::cout << "jls fmt\n\nUso:\n  jls fmt [--check] <arquivo.jls|diretorio>\n";
    else if (comando == "lint")
        std::cout << "jls lint\n\nUso:\n  jls lint <arquivo.jls|diretorio>\n";
    else if (comando == "self-update")
        std::cout << "Uso: jls self-update [check]\nAlias legado: jls update check\n";
    else
        std::cout << "Use: jls --help\n";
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

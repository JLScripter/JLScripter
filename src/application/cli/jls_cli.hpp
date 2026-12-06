#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <memory>
#include "application/cli/command_router.hpp"

class Terminal;
class CommandRouter;

class JlsCli {
    public:
    JlsCli();
    explicit JlsCli(Terminal & terminal);
    ~JlsCli();
    int run(int argc, char * argv[]);
    int executar(const std::vector < std::string > & argumentos);
    // Metadata only: no handler may outlive this CLI instance.
    std::vector < CliCommand > commandMetadata() const;

    private:
    Terminal * terminalInstance = nullptr;
    std::unique_ptr < Terminal > ownedTerminal;
    bool verbose = false;

    Terminal & terminal();
    CommandRouter criarRoteador();

    int novo(const std::vector < std::string > & argumentos);
    int executarProjeto(const std::vector < std::string > & argumentos);
    int visualizarProjeto(const std::vector < std::string > & argumentos);
    int listarTargets(const std::vector < std::string > & argumentos);
    int limparBuild(const std::vector < std::string > & argumentos);
    int compilarProjeto(const std::vector < std::string > & argumentos);
    int compilarBytecode(const std::vector < std::string > & argumentos);
    int verificarBytecode(const std::vector < std::string > & argumentos);
    int iniciarProjeto(const std::vector < std::string > & argumentos);
    int testar(const std::vector < std::string > & argumentos);
    int formatar(const std::vector < std::string > & argumentos);
    int analisar(const std::vector < std::string > & argumentos);
    int corrigir(const std::vector < std::string > & argumentos);
    int inspectorCmd(const std::vector<std::string>&argumentos);
    int explainCmd(const std::vector<std::string>&argumentos);
    int cliEngine(const std::vector<std::string> &argumentos);
    int ia(const std::vector < std::string > & argumentos);
    int configCmd(const std::vector < std::string > & argumentos);
    int atualizarCli(const std::vector < std::string > & argumentos);
    int devCmd(const std::vector < std::string > & argumentos);
    int languageCmd(const std::vector < std::string > & argumentos);
    int selfhostCmd(const std::vector < std::string > & argumentos);
    int atualizarPacote(const std::string & nome);
    int publicarPacote(const std::string & nome);
    int desinstalar(const std::vector < std::string > & argumentos) const;
    int doctor(const std::vector < std::string > & argumentos);
    int indisponivel(const std::string & comando, const std::string & detalhe);
    void ajuda() const;
    void ajudaComando(const std::string & comando) const;
    void ajudaDev() const;
    bool criarProjeto(const std::string & tipo, const std::string & nome) const;
    std::filesystem::path localizarPacote(const std::string & nome) const;
};

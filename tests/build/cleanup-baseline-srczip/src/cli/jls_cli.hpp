#pragma once

#include <string>
#include <vector>
#include <filesystem>

class Terminal;

class JlsCli
{
public:
    explicit JlsCli(Terminal& terminal);
    int executar(const std::vector<std::string>& argumentos);

private:
    Terminal& terminal;

    int novo(const std::vector<std::string>& argumentos);
    int executarProjeto(const std::vector<std::string>& argumentos);
    int compilarProjeto(const std::vector<std::string>& argumentos);
    int compilarBytecode(const std::vector<std::string>& argumentos);
    int iniciarProjeto(const std::vector<std::string>& argumentos);
    int testar(const std::vector<std::string>& argumentos);
    int formatar(const std::vector<std::string>& argumentos);
    int analisar(const std::vector<std::string>& argumentos);
    int corrigir(const std::vector<std::string>& argumentos);
    int ia(const std::vector<std::string>& argumentos);
    int configCmd(const std::vector<std::string>& argumentos);
    int atualizarCli(const std::vector<std::string>& argumentos);
    int devCmd(const std::vector<std::string>& argumentos);
    int atualizarPacote(const std::string& nome);
    int publicarPacote(const std::string& nome);
    int desinstalar(const std::vector<std::string>& argumentos) const;
    int doctor();
    int indisponivel(const std::string& comando, const std::string& detalhe);
    void ajuda() const;
    void ajudaDev() const;
    bool criarProjeto(const std::string& tipo, const std::string& nome) const;
    std::filesystem::path localizarPacote(const std::string& nome) const;
};

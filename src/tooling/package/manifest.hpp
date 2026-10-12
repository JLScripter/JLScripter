#pragma once

#include "jls_version.hpp"

#include <string>
#include <unordered_map>
#include <filesystem>
#include <vector>

struct PackageInfo
{
    std::string nome;
    std::string arquivo;
    std::string versao = JLS_VERSION;
    std::string autor;
    std::string descricao;
    std::string atualizadoEm;
    std::vector<std::string> dependencias;
    std::unordered_map<std::string, std::string> apelidos;
};

class PackageManifest
{
public:
    static std::string nomeArquivo(const std::string &nome);
    static void salvar(const std::filesystem::path &diretorio, const std::string &nome, const std::string &tipo,
                       const std::string &arquivoPrincipal,
                       const std::unordered_map<std::string, std::string> &dados);
    static PackageInfo lerFonte(const std::filesystem::path &arquivoFonte);
    static void salvarPacote(const std::filesystem::path &diretorio, const PackageInfo &pacote);
};

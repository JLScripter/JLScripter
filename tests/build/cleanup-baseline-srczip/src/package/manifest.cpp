#include "manifest.hpp"

#include <cctype>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <chrono>
#include <iomanip>
#include <sstream>

#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"

namespace
{
    std::string escapar(const std::string &texto)
    {
        std::string resultado;
        for (char c : texto)
        {
            if (c == '\\' || c == '"')
                resultado += '\\';
            resultado += c;
        }
        return resultado;
    }

    namespace
    {
        std::string textoDoNo(ASTNode *no)
        {
            if (auto *texto = dynamic_cast<StringNode *>(no))
                return texto->valor;
            if (auto *numero = dynamic_cast<NumberNode *>(no))
                return std::to_string(numero->valor);
            if (auto *booleano = dynamic_cast<BooleanNode *>(no))
                return booleano->valor ? "true" : "false";
            return "";
        }

        std::string semHash(std::string nome)
        {
            if (!nome.empty() && nome.front() == '#')
                nome.erase(0, 1);
            return nome;
        }
    }
}

std::string PackageManifest::nomeArquivo(const std::string &nome)
{
    std::string arquivo = nome;
    for (char &c : arquivo)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return arquivo + ".json";
}

void PackageManifest::salvar(const std::filesystem::path &diretorio, const std::string &nome, const std::string &tipo,
                             const std::string &arquivoPrincipal,
                             const std::unordered_map<std::string, std::string> &dados)
{
    std::filesystem::create_directories(diretorio);
    std::ofstream saida(diretorio / nomeArquivo(nome), std::ios::binary);
    if (!saida)
        throw std::runtime_error("Nao foi possivel criar o manifesto da biblioteca.");

    saida << "{\n";
    saida << "  \"nome\": \"" << escapar(nome) << "\",\n";
    saida << "  \"versao\": \"" << escapar(dados.count("versao") ? dados.at("versao") : JLS_VERSION) << "\",\n";
    saida << "  \"tipo\": \"" << tipo << "\"";
    if (!arquivoPrincipal.empty())
        saida << ",\n  \"principal\": \"" << escapar(arquivoPrincipal) << "\"";
    for (const auto &[chave, valor] : dados)
    {
        if (chave == "nome" || chave == "versao")
            continue;
        saida << ",\n  \"" << escapar(chave) << "\": \"" << escapar(valor) << "\"";
    }
    saida << "\n}\n";
}

PackageInfo PackageManifest::lerFonte(const std::filesystem::path &arquivoFonte)
{
    std::ifstream entrada(arquivoFonte, std::ios::binary);
    if (!entrada)
        throw std::runtime_error("Arquivo principal nao encontrado: " + arquivoFonte.string());
    const std::string codigo((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
    Lexer lexer(codigo);
    Parser parser(lexer.analisar());
    const auto arvore = parser.analisar();

    PackageInfo pacote;
    pacote.arquivo = arquivoFonte.filename().string();
    pacote.nome = arquivoFonte.stem().string();
    bool possuiInfo = false;
    bool possuiPack = false;

    for (ASTNode *no : arvore)
    {
        if (auto *info = dynamic_cast<InfoNode *>(no))
        {
            possuiInfo = true;
            for (const auto &[chave, valor] : info->propriedades)
            {
                const std::string texto = textoDoNo(valor);
                if (chave == "nome" && !texto.empty())
                    pacote.nome = texto;
                else if (chave == "versao")
                    pacote.versao = texto;
                else if (chave == "autor")
                    pacote.autor = texto;
                else if (chave == "descricao")
                    pacote.descricao = texto;
            }
        }
        else if (auto *biblioteca = dynamic_cast<LibraryNode *>(no))
        {
            if (biblioteca->nome == "Pack")
                possuiPack = true;
        }
        else if (auto *importacao = dynamic_cast<ImportNode *>(no))
            pacote.dependencias.push_back(semHash(importacao->pacote));
        else if (auto *imports = dynamic_cast<ImportListNode *>(no))
            for (ImportNode *item : imports->imports)
                pacote.dependencias.push_back(semHash(item->pacote));
        else if (auto *aliases = dynamic_cast<AliasListNode *>(no))
            for (const auto &[biblioteca, apelido] : aliases->apelidos)
                pacote.apelidos[semHash(biblioteca)] = apelido;
    }

    for (const auto &[biblioteca, apelido] : pacote.apelidos)
    {
        if (std::find(pacote.dependencias.begin(), pacote.dependencias.end(), biblioteca) == pacote.dependencias.end())
            throw std::runtime_error("Apelido '" + apelido + "' referencia '" + biblioteca + "', que nao foi importada.");
    }
    if (!possuiInfo)
        throw std::runtime_error("Bloco info{} obrigatorio nao encontrado.");
    if (pacote.nome.empty() || pacote.versao.empty() || pacote.autor.empty() || pacote.descricao.empty())
        throw std::runtime_error("info{} exige os campos nome, versao, autor e descricao preenchidos.");
    if (!possuiPack)
        throw std::runtime_error("Classe principal obrigatoria nao encontrada: class Pack{}.");
    return pacote;
}

void PackageManifest::salvarPacote(const std::filesystem::path &diretorio, const PackageInfo &pacote)
{
    std::filesystem::create_directories(diretorio);
    std::ofstream saida(diretorio / "pacote.json", std::ios::binary);
    if (!saida)
        throw std::runtime_error("Nao foi possivel gerar pacote.json.");
    saida << "{\n";
    const auto agora = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::ostringstream data;
    data << std::put_time(std::localtime(&agora), "%Y-%m-%dT%H:%M:%S");
    saida << "  \"nome\": \"" << escapar(pacote.nome) << "\",\n";
    saida << "  \"arquivo\": \"" << escapar(pacote.arquivo) << "\",\n";
    saida << "  \"versao\": \"" << escapar(pacote.versao) << "\",\n";
    saida << "  \"autor\": \"" << escapar(pacote.autor) << "\",\n";
    saida << "  \"descricao\": \"" << escapar(pacote.descricao) << "\",\n";
    saida << "  \"atualizadoEm\": \"" << data.str() << "\",\n";
    saida << "  \"dependencias\": [";
    for (size_t i = 0; i < pacote.dependencias.size(); ++i)
    {
        if (i)
            saida << ", ";
        saida << "\"" << escapar(pacote.dependencias[i]) << "\"";
    }
    saida << "],\n  \"apelidos\": {";
    bool primeiro = true;
    for (const auto &[biblioteca, apelido] : pacote.apelidos)
    {
        if (!primeiro)
            saida << ", ";
        saida << "\"" << escapar(biblioteca) << "\": \"" << escapar(apelido) << "\"";
        primeiro = false;
    }
    saida << "}\n}\n";
}

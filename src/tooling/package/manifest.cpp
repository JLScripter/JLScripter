#include "tooling/package/manifest.hpp"

#include <cctype>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <chrono>
#include <iomanip>
#include <regex>
#include <sstream>

#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"

namespace
{
    constexpr std::uintmax_t tamanhoMaximoManifesto = 1024ULL * 1024ULL;

    void validarNomePacote(const std::string& nome)
    {
        static const std::regex padrao("^[A-Za-z][A-Za-z0-9_.-]{0,127}$");
        if (!std::regex_match(nome, padrao) || nome.find("..") != std::string::npos)
            throw std::runtime_error("Manifesto invalido: nome de pacote inseguro.");
    }

    void validarCaminhoRelativo(const std::string& caminho)
    {
        if (caminho.empty()) return;
        const std::filesystem::path p = std::filesystem::u8path(caminho);
        if (p.is_absolute()) throw std::runtime_error("Manifesto invalido: arquivo principal deve ser relativo.");
        for (const auto& parte : p)
            if (parte == "..") throw std::runtime_error("Manifesto invalido: path traversal no arquivo principal.");
    }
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

    std::string desescaparJson(const std::string &texto)
    {
        std::string resultado;
        for (size_t i = 0; i < texto.size(); ++i)
        {
            if (texto[i] != '\\' || i + 1 >= texto.size())
            {
                resultado += texto[i];
                continue;
            }
            const char proximo = texto[++i];
            if (proximo == 'n') resultado += '\n';
            else if (proximo == 'r') resultado += '\r';
            else if (proximo == 't') resultado += '\t';
            else resultado += proximo;
        }
        return resultado;
    }

    std::string campoJson(const std::string &json, const std::string &campo)
    {
        const std::regex padrao("\\\"" + campo + "\\\"\\s*:\\s*\\\"((?:\\\\.|[^\\\"])*)\\\"");
        std::smatch encontrado;
        return std::regex_search(json, encontrado, padrao) ? desescaparJson(encontrado[1].str()) : "";
    }

    std::string semHash(std::string nome)
    {
        if (!nome.empty() && nome.front() == '#')
            nome.erase(0, 1);
        return nome;
    }
}

std::string PackageManifest::nomeArquivo(const std::string &nome)
{
    validarNomePacote(nome);
    std::string arquivo = nome;
    for (char &c : arquivo)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return arquivo + ".json";
}

void PackageManifest::salvar(const std::filesystem::path &diretorio, const std::string &nome, const std::string &tipo,
                             const std::string &arquivoPrincipal,
                             const std::unordered_map<std::string, std::string> &dados)
{
    validarNomePacote(nome);
    validarCaminhoRelativo(arquivoPrincipal);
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
    const std::filesystem::path caminhoManifesto = arquivoFonte.parent_path() / "jls.json";
    std::error_code ec;
    const auto tamanhoManifesto = std::filesystem::file_size(caminhoManifesto, ec);
    if (!ec && tamanhoManifesto > tamanhoMaximoManifesto)
        throw std::runtime_error("Manifesto jls.json excede o limite seguro de 1 MiB.");
    std::ifstream manifesto(caminhoManifesto, std::ios::binary);
    if (!manifesto)
        throw std::runtime_error("Manifesto jls.json não encontrado ao lado do arquivo principal.");
    const std::string json((std::istreambuf_iterator<char>(manifesto)), std::istreambuf_iterator<char>());
    pacote.nome = campoJson(json, "nome");
    pacote.versao = campoJson(json, "versao");
    pacote.autor = campoJson(json, "autor");
    pacote.descricao = campoJson(json, "descricao");
    if (pacote.nome.empty())
        pacote.nome = arquivoFonte.stem().string();
    validarNomePacote(pacote.nome);
    if (pacote.versao.empty())
        pacote.versao = JLS_VERSION;

    for (ASTNode *no : arvore)
    {
        if (auto *importacao = dynamic_cast<ImportNode *>(no))
        {
            pacote.dependencias.push_back(semHash(importacao->pacote));
            if (!importacao->apelido.empty())
                pacote.apelidos[semHash(importacao->pacote)] = importacao->apelido;
        }
        else if (auto *imports = dynamic_cast<ImportListNode *>(no))
        {
            for (ImportNode *item : imports->imports)
            {
                pacote.dependencias.push_back(semHash(item->pacote));
                if (!item->apelido.empty())
                    pacote.apelidos[semHash(item->pacote)] = item->apelido;
            }
        }
    }

    for (const auto &[biblioteca, apelido] : pacote.apelidos)
    {
        if (std::find(pacote.dependencias.begin(), pacote.dependencias.end(), biblioteca) == pacote.dependencias.end())
            throw std::runtime_error("Apelido '" + apelido + "' referencia '" + biblioteca + "', que nao foi importada.");
    }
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

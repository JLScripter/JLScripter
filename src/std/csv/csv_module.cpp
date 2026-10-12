#include "std/csv/csv_module.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace
{
using Tabela = std::vector<std::vector<std::string>>;

Tabela analisarCsv(const std::string &texto, char separador)
{
    Tabela linhas(1);
    std::string campo;
    bool aspas = false;
    std::size_t inicio = 0;
    if (texto.size() >= 3 && static_cast<unsigned char>(texto[0]) == 0xEF &&
        static_cast<unsigned char>(texto[1]) == 0xBB && static_cast<unsigned char>(texto[2]) == 0xBF)
        inicio = 3;
    for (std::size_t i = inicio; i < texto.size(); ++i)
    {
        const char c = texto[i];
        if (aspas)
        {
            if (c == '"' && i + 1 < texto.size() && texto[i + 1] == '"')
            {
                campo += '"';
                ++i;
            }
            else if (c == '"') aspas = false;
            else campo += c;
            continue;
        }
        if (c == '"') aspas = true;
        else if (c == separador)
        {
            linhas.back().push_back(campo);
            campo.clear();
        }
        else if (c == '\n')
        {
            if (!campo.empty() && campo.back() == '\r') campo.pop_back();
            linhas.back().push_back(campo);
            campo.clear();
            linhas.emplace_back();
        }
        else campo += c;
    }
    if (aspas) throw std::runtime_error("#csv encontrou um campo com aspas não finalizadas.");
    if (!campo.empty() || !linhas.back().empty()) linhas.back().push_back(campo);
    if (!linhas.empty() && linhas.back().empty()) linhas.pop_back();
    return linhas;
}

char separador(const std::vector<Value> &argumentos, const std::string &funcao)
{
    if (argumentos.size() < 2) return ',';
    const std::string valor = argumentos[1].tipo == ValueType::OBJECT && argumentos[1].objeto && argumentos[1].objeto->existe("separator")
                                  ? ModuleUtils::opcaoTexto(argumentos[1], "separator", ",", funcao)
                                  : ModuleUtils::opcaoTexto(argumentos[1], "separador", ",", funcao);
    if (valor.size() != 1) throw std::runtime_error("#" + funcao + ": separador deve ter um caractere.");
    return valor.front();
}

std::string escaparCampo(const std::string &valor, char separador)
{
    if (valor.find_first_of(std::string() + separador + "\"\r\n") == std::string::npos) return valor;
    std::string saida = "\"";
    for (char c : valor) saida += c == '"' ? "\"\"" : std::string(1, c);
    return saida + "\"";
}
}

Module *CsvModule::criar()
{
    auto *csv = new Module("csv");
    csv->definirNativo("ler", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 2, "csv.ler");
        const std::string caminho = ModuleUtils::texto(a, 0, "csv.ler");
        std::ifstream entrada(caminho, std::ios::binary);
        if (!entrada) throw std::runtime_error("Arquivo nao encontrado: " + caminho + " (#csv.ler)");
        const Tabela tabela = analisarCsv(std::string(std::istreambuf_iterator<char>(entrada), {}), separador(a, "csv.ler"));
        auto *resultado = new List();
        if (tabela.empty()) return Value::fromLista(resultado);
        const auto &cabecalho = tabela.front();
        for (std::size_t linha = 1; linha < tabela.size(); ++linha)
        {
            if (tabela[linha].size() != cabecalho.size())
                throw std::runtime_error("#csv.ler: linha " + std::to_string(linha + 1) + " possui quantidade incorreta de campos.");
            auto *objeto = new Object();
            for (std::size_t coluna = 0; coluna < cabecalho.size(); ++coluna)
                objeto->definir(cabecalho[coluna], Value::fromString(tabela[linha][coluna]));
            resultado->adicionar(Value::fromObject(objeto));
        }
        return Value::fromLista(resultado);
    });
    csv->definirNativo("escrever", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 2, 3, "csv.escrever");
        const std::string caminho = ModuleUtils::texto(a, 0, "csv.escrever");
        if (a[1].tipo != ValueType::LISTA || !a[1].lista)
            throw std::runtime_error("ArgumentError: #csv.escrever exige uma lista de objetos.");
        const char sep = a.size() >= 3
                             ? ([](const Value &opcao) {
                                   const std::string valor = opcao.tipo == ValueType::OBJECT && opcao.objeto && opcao.objeto->existe("separator")
                                                                 ? ModuleUtils::opcaoTexto(opcao, "separator", ",", "csv.escrever")
                                                                 : ModuleUtils::opcaoTexto(opcao, "separador", ",", "csv.escrever");
                                   if (valor.size() != 1) throw std::runtime_error("#csv.escrever: separador deve ter um caractere.");
                                   return valor.front();
                               })(a[2])
                             : ',';
        std::ofstream saida(caminho, std::ios::binary | std::ios::trunc);
        if (!saida) throw std::runtime_error("#csv.escrever não conseguiu abrir '" + caminho + "'.");
        if (a[1].lista->valores.empty()) return Value::fromNumber(0);
        const Value &primeiro = a[1].lista->valores.front();
        if (primeiro.tipo != ValueType::OBJECT || !primeiro.objeto)
            throw std::runtime_error("ArgumentError: #csv.escrever exige objetos na lista.");
        const auto colunas = primeiro.objeto->ordem();
        for (std::size_t i = 0; i < colunas.size(); ++i)
            saida << (i ? std::string(1, sep) : "") << escaparCampo(colunas[i], sep);
        saida << '\n';
        for (const Value &linha : a[1].lista->valores)
        {
            if (linha.tipo != ValueType::OBJECT || !linha.objeto)
                throw std::runtime_error("ArgumentError: #csv.escrever exige objetos na lista.");
            for (std::size_t i = 0; i < colunas.size(); ++i)
            {
                if (!linha.objeto->existe(colunas[i]))
                    throw std::runtime_error("#csv.escrever: objeto não possui a coluna '" + colunas[i] + "'.");
                saida << (i ? std::string(1, sep) : "") << escaparCampo(linha.objeto->obter(colunas[i]).toString(), sep);
            }
            saida << '\n';
        }
        return Value::fromNumber(static_cast<double>(a[1].lista->valores.size()));
    });
    csv->definirAliasNativo("read", "ler");
    csv->definirAliasNativo("write", "escrever");
    return csv;
}

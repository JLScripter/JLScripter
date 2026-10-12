#include "std/cli/cli_app.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
std::string opcaoTexto(Object *objeto, const std::string &nome, const std::string &padrao = "")
{
    if (!objeto || !objeto->existe(nome)) return padrao;
    return objeto->obter(nome).toString();
}

Value converter(const std::string &texto, const std::string &tipo, const std::string &nome)
{
    try
    {
        if (tipo == "int") return Value::fromNumber(std::stoll(texto));
        if (tipo == "float") return Value::fromNumber(std::stod(texto));
        if (tipo == "bool") return Value::fromBoolean(texto == "true" || texto == "1" || texto == "sim");
        return Value::fromString(texto);
    }
    catch (const std::exception &) { throw std::runtime_error("#cli: valor inválido para --" + nome + " (tipo " + tipo + ")."); }
}
}

CliApp::CliApp(std::string nome, CliModule::CallbackFactory fabrica)
    : NativeObject("cli.app"), nomeApp(std::move(nome)), callbackFactory(std::move(fabrica)) {}

bool CliApp::possuiMetodo(const std::string &nome) const
{
    return nome == "comando" || nome == "command" || nome == "arg" || nome == "flag" ||
           nome == "versao" || nome == "version" || nome == "executar" || nome == "run";
}

void CliApp::ajuda() const
{
    std::cout << nomeApp;
    if (!versaoApp.empty()) std::cout << " " << versaoApp;
    std::cout << "\n\nUso: " << nomeApp << " <comando> [opções]\n";
    if (!ordemComandos.empty())
    {
        std::cout << "\nComandos:\n";
        for (const auto &nome : ordemComandos) std::cout << "  " << nome << "\n";
    }
    if (!ordemOpcoes.empty())
    {
        std::cout << "\nOpções:\n";
        for (const auto &nome : ordemOpcoes)
        {
            const auto &opcao = opcoes.at(nome);
            std::cout << "  --" << nome << (opcao.flag ? "" : " <" + opcao.tipo + ">")
                      << (opcao.descricao.empty() ? "" : "  " + opcao.descricao) << "\n";
        }
    }
    std::cout << "  --help\n  --version\n";
}

Value CliApp::executar()
{
    const std::vector<std::string> args = CliModule::argumentos();
    if (args.empty() || std::find(args.begin(), args.end(), "--help") != args.end()) { ajuda(); return Value::fromNumber(0); }
    if (args[0] == "--version")
    {
        if (versaoApp.empty()) throw std::runtime_error("#cli: versão não configurada.");
        std::cout << versaoApp << "\n"; return Value::fromNumber(0);
    }
    const auto comando = comandos.find(args[0]);
    if (comando == comandos.end()) throw std::runtime_error("#cli: comando desconhecido: " + args[0]);
    auto *valores = new Object();
    for (const auto &nome : ordemOpcoes)
    {
        const auto &opcao = opcoes.at(nome);
        valores->definir(nome, opcao.flag ? Value::fromBoolean(false) : opcao.padrao);
    }
    auto *posicionais = new List();
    for (std::size_t i = 1; i < args.size(); ++i)
    {
        if (args[i].rfind("--", 0) != 0) { posicionais->adicionar(Value::fromString(args[i])); continue; }
        std::string nome = args[i].substr(2), valor;
        const auto igual = nome.find('=');
        if (igual != std::string::npos) { valor = nome.substr(igual + 1); nome.resize(igual); }
        const auto encontrado = opcoes.find(nome);
        if (encontrado == opcoes.end()) throw std::runtime_error("#cli: opção desconhecida: --" + nome);
        if (encontrado->second.flag) valores->atribuir(nome, Value::fromBoolean(true));
        else
        {
            if (valor.empty())
            {
                if (++i >= args.size()) throw std::runtime_error("#cli: --" + nome + " exige um valor.");
                valor = args[i];
            }
            valores->atribuir(nome, converter(valor, encontrado->second.tipo, nome));
        }
    }
    valores->definir("posicionais", Value::fromLista(posicionais));
    comando->second({Value::fromObject(valores)});
    return Value::fromNumber(0);
}

Value CliApp::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    if (nome == "comando" || nome == "command")
    {
        ModuleUtils::quantidade(a, 2, 2, "cli.comando");
        const std::string comando = ModuleUtils::texto(a, 0, "cli.comando");
        if (a[1].tipo != ValueType::FUNCTION || !a[1].funcao) throw std::runtime_error("ArgumentError: cli.comando exige callback.");
        if (!comandos.count(comando)) ordemComandos.push_back(comando);
        comandos[comando] = callbackFactory(a[1].funcao);
        return Value::null();
    }
    if (nome == "arg" || nome == "flag")
    {
        ModuleUtils::quantidade(a, 2, 2, "cli." + nome);
        const std::string chave = ModuleUtils::texto(a, 0, "cli." + nome);
        if (a[1].tipo != ValueType::OBJECT || !a[1].objeto) throw std::runtime_error("ArgumentError: cli." + nome + " exige objeto de configuração.");
        Opcao opcao; opcao.nome = chave; opcao.flag = nome == "flag";
        opcao.tipo = opcao.flag ? "bool" : opcaoTexto(a[1].objeto, "tipo", opcaoTexto(a[1].objeto, "type", "str"));
        opcao.descricao = opcaoTexto(a[1].objeto, "descricao", opcaoTexto(a[1].objeto, "description"));
        if (a[1].objeto->existe("padrao")) opcao.padrao = a[1].objeto->obter("padrao");
        else if (a[1].objeto->existe("default")) opcao.padrao = a[1].objeto->obter("default");
        if (!opcoes.count(chave)) ordemOpcoes.push_back(chave);
        opcoes[chave] = opcao;
        return Value::null();
    }
    if (nome == "versao" || nome == "version") { ModuleUtils::quantidade(a, 1, 1, "cli." + nome); versaoApp = ModuleUtils::texto(a, 0, "cli." + nome); return Value::null(); }
    if (nome == "executar" || nome == "run") { ModuleUtils::quantidade(a, 0, 0, "cli." + nome); return executar(); }
    return NativeObject::executarMetodo(nome, a);
}

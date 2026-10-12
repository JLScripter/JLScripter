#include "std/test/test_module.hpp"

#include "std/common/module_utils.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"

#include <iostream>
#include <mutex>
#include <stdexcept>

namespace
{
    std::mutex estadoMutex;
    TestSummary estado;
    [[noreturn]] void falhar(const std::string &mensagem) { throw std::runtime_error("TestAssertionError: " + mensagem); }
    void dois(const std::vector<Value> &a, const std::string &nome) { ModuleUtils::quantidade(a, 2, 2, "test." + nome); }
    void um(const std::vector<Value> &a, const std::string &nome) { ModuleUtils::quantidade(a, 1, 1, "test." + nome); }
    double numero(const Value &valor, const std::string &nome)
    {
        if (valor.tipo != ValueType::NUMBER)
            falhar(nome + " exige números.");
        return valor.numero;
    }
}

void TestModule::reiniciar()
{
    std::lock_guard<std::mutex> trava(estadoMutex);
    estado = {};
}
TestSummary TestModule::resumo()
{
    std::lock_guard<std::mutex> trava(estadoMutex);
    return estado;
}

Module *TestModule::criar(CallbackFactory criarCallback)
{
    auto *teste = new Module("test");
    teste->definirNativo("__call", [criarCallback](const std::vector<Value> &a)
                         {
        ModuleUtils::quantidade(a, 2, 2, "test");
        const std::string nome = ModuleUtils::texto(a, 0, "test");
        if (a[1].tipo != ValueType::FUNCTION || !a[1].funcao) throw std::runtime_error("ArgumentError: teste(nome, callback) exige uma função.");
        try
        {
            criarCallback(a[1].funcao)({});
            { std::lock_guard<std::mutex> trava(estadoMutex); ++estado.aprovados; }
            std::cout << "✓ " << nome << "\n";
            return Value::fromBoolean(true);
        }
        catch (const std::exception &erro)
        {
            { std::lock_guard<std::mutex> trava(estadoMutex); ++estado.falhos; }
            std::cout << "✗ " << nome << "\n\n" << erro.what() << "\n";
            return Value::fromBoolean(false);
        } });
    teste->definirNativo("igual", [](const std::vector<Value> &a)
                         { dois(a, "igual"); if (!(a[0] == a[1])) falhar("Esperado: " + a[1].toString() + "\nRecebido: " + a[0].toString()); return Value::null(); });
    teste->definirNativo("diferente", [](const std::vector<Value> &a)
                         { dois(a, "diferente"); if (a[0] == a[1]) falhar("Os valores deveriam ser diferentes: " + a[0].toString()); return Value::null(); });
    teste->definirNativo("verdadeiro", [](const std::vector<Value> &a)
                         { um(a, "verdadeiro"); if (!a[0].verdadeiro()) falhar("Esperado valor verdadeiro, recebido: " + a[0].toString()); return Value::null(); });
    teste->definirNativo("falso", [](const std::vector<Value> &a)
                         { um(a, "falso"); if (a[0].verdadeiro()) falhar("Esperado valor falso, recebido: " + a[0].toString()); return Value::null(); });
    teste->definirNativo("maior", [](const std::vector<Value> &a)
                         { dois(a, "maior"); if (!(numero(a[0], "maior") > numero(a[1], "maior"))) falhar(a[0].toString() + " não é maior que " + a[1].toString()); return Value::null(); });
    teste->definirNativo("menor", [](const std::vector<Value> &a)
                         { dois(a, "menor"); if (!(numero(a[0], "menor") < numero(a[1], "menor"))) falhar(a[0].toString() + " não é menor que " + a[1].toString()); return Value::null(); });
    teste->definirNativo("nulo", [](const std::vector<Value> &a)
                         { um(a, "nulo"); if (a[0].tipo != ValueType::NULL_VALUE) falhar("Esperado nulo, recebido: " + a[0].toString()); return Value::null(); });
    teste->definirNativo("naoNulo", [](const std::vector<Value> &a)
                         { um(a, "naoNulo"); if (a[0].tipo == ValueType::NULL_VALUE) falhar("O valor não deveria ser nulo."); return Value::null(); });
    teste->definirNativo("contem", [](const std::vector<Value> &a)
                         {
        dois(a, "contem");
        if (a[0].tipo != ValueType::LISTA || !a[0].lista)
            falhar("teste.contem exige uma lista.");
        if (!a[0].lista->contem(a[1]))
            falhar("A lista não contém: " + a[1].toString());
        return Value::null(); });
    teste->definirNativo("erro", [criarCallback](const std::vector<Value> &a)
                         {
        um(a, "erro"); if (a[0].tipo != ValueType::FUNCTION || !a[0].funcao) falhar("teste.erro exige uma função.");
        try { criarCallback(a[0].funcao)({}); } catch (...) { return Value::null(); }
        falhar("Era esperado que a função lançasse um erro."); });
    for (const auto &[alias, original] : std::vector<std::pair<std::string, std::string>>{
             {"equal", "igual"}, {"notEqual", "diferente"}, {"isTrue", "verdadeiro"}, {"isFalse", "falso"}, {"greater", "maior"}, {"less", "menor"}, {"isNull", "nulo"}, {"isNotNull", "naoNulo"}, {"contains", "contem"}, {"throws", "erro"}})
        teste->definirAliasNativo(alias, original);
    return teste;
}

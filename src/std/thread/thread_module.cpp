#include "std/thread/thread_module.hpp"

#include "std/thread/thread_task.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"

#include <memory>
#include <stdexcept>

Module *ThreadModule::criar(CallbackFactory criarCallback)
{
    auto *modulo = new Module("thread");
    modulo->definirNativo("criar", [criarCallback](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "thread.criar");
        if (a[0].tipo != ValueType::FUNCTION || !a[0].funcao)
            throw std::runtime_error("ArgumentError: #thread.criar exige uma função.");
        return Value::fromNative(std::make_shared<ThreadTask>(criarCallback(a[0].funcao)));
    });
    modulo->definirNativo("executar", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "thread.executar");
        if (a[0].tipo != ValueType::LISTA || !a[0].lista)
            throw std::runtime_error("ArgumentError: #thread.executar exige uma lista de tarefas.");
        std::vector<std::shared_ptr<ThreadTask>> tarefas;
        for (const auto &item : a[0].lista->valores)
        {
            auto tarefa = item.tipo == ValueType::NATIVE_OBJECT ? std::dynamic_pointer_cast<ThreadTask>(item.nativo) : nullptr;
            if (!tarefa) throw std::runtime_error("ArgumentError: #thread.executar recebeu item que não é tarefa.");
            tarefas.push_back(tarefa);
        }
        for (const auto &tarefa : tarefas) tarefa->iniciar();
        auto *resultados = new List();
        for (const auto &tarefa : tarefas) resultados->adicionar(tarefa->esperar());
        return Value::fromLista(resultados);
    });
    modulo->definirAliasNativo("create", "criar");
    modulo->definirAliasNativo("run", "executar");
    return modulo;
}

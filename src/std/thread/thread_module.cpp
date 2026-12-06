#include "std/thread/thread_module.hpp"

#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "std/common/module_utils.hpp"
#include "std/thread/thread_executor.hpp"
#include "std/thread/thread_task.hpp"
#include <unordered_set>

#include <memory>
#include <stdexcept>

Module * ThreadModule::criar(CallbackFactory criarCallback) {
    auto * modulo = new Module("thread");
    modulo->definirNativo("criar", [criarCallback](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "thread.criar");
            if (a[0].tipo != ValueType::FUNCTION ||!a[0].funcao)
            throw std::runtime_error(
                "ArgumentError: #thread.criar exige uma função.");
            return Value::fromNative(
                std::make_shared < ThreadTask >(criarCallback(a[0].funcao)));
        });
    modulo->definirNativo("executar", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 1, 1, "thread.executar");
            if (a[0].tipo != ValueType::LISTA ||!a[0].lista)
            throw std::runtime_error(
                "ArgumentError: #thread.executar exige uma lista de tarefas.");
            std::vector < std::shared_ptr < ThreadTask >> tarefas;
            std::unordered_set < ThreadTask * > seen;
            for (const auto & item: a[0].lista->valores) {
                auto tarefa = item.tipo == ValueType::NATIVE_OBJECT
                ?std::dynamic_pointer_cast < ThreadTask >(item.nativo)
                : nullptr;
                if (!tarefa)
                throw std::runtime_error(
                    "ArgumentError: #thread.executar recebeu item que não é tarefa.");
                if (!seen.insert(tarefa.get()).second ||
                    tarefa->obterPropriedade("active").booleano ||
                    tarefa->obterPropriedade("finished").booleano)
                throw JLRuntimeError(JLErrorCode::ARGUMENT,
                    "Tarefa duplicada ou ja iniciada.", "thread.run");
                tarefas.push_back(tarefa);
            }
            for (const auto & tarefa: tarefas)
            tarefa->iniciar();
            auto resultados = std::make_shared < List >();
            for (const auto & tarefa: tarefas)
            resultados->adicionar(tarefa->esperar());
            return Value::fromOwnedLista(resultados);
        });
    modulo->definirNativo(
        "cancelamentoSolicitado", [](const std::vector < Value > & a) {
            ModuleUtils::quantidade(a, 0, 0, "thread.cancellationRequested");
            return Value::fromBoolean(jls::cancellation::requested());
        });
    modulo->definirAliasNativo("cancellationRequested", "cancelamentoSolicitado");
    modulo->definirNativo("limites", [](const std::vector < Value > & a) {
        ModuleUtils::quantidade(a, 0, 0, "thread.limits");
            auto result = std::make_shared < Object >();
            result->definir("maxThreads",
                Value::fromNumber(jls::threads::concurrency()));
            result->definir("maxQueue", Value::fromNumber(jls::threads::queueLimit()));
            return Value::fromOwnedObject(result);
        });
    modulo->definirAliasNativo("limits", "limites");
    modulo->definirAliasNativo("create", "criar");
    modulo->definirAliasNativo("run", "executar");
    return modulo;
}

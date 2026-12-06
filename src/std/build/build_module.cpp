#include "std/build/build_module.hpp"

#include "runtime/core/module.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/object.hpp"
#include "std/common/module_utils.hpp"
#include "tooling/build/native_project_graph.hpp"
#include "application/dev/native_build.hpp"
#include <cmath>
#include <mutex>

namespace {
[[noreturn]] void invalid(const std::string& message)
{
    throw JLRuntimeError(JLErrorCode::ARGUMENT, message, "build");
}

using Callback = std::function<Value(const std::vector<Value>&)>;

class BuildProject final : public NativeObject
{
public:
    BuildProject(std::filesystem::path root, ModuleCallbackFactory factory)
        : NativeObject("BuildProject"), root(std::move(root)), factory(std::move(factory)) {}

    bool possuiMetodo(const std::string& name) const override
    {
        return name == "configurar" || name == "configure" || name == "ao" ||
               name == "on" || name == "compilar" || name == "compile";
    }

    Value executarMetodo(const std::string& method, const std::vector<Value>& args) override
    {
        if (method == "configurar" || method == "configure") {
            ModuleUtils::quantidade(args, 1, 1, "build.configure");
            configure(args.front());
            return Value::semRetorno();
        }
        if (method == "ao" || method == "on") {
            ModuleUtils::quantidade(args, 2, 2, "build.on");
            const auto event = ModuleUtils::texto(args, 0, "build.on");
            const auto& function = args[1];
            if ((event != "progresso" && event != "progress") ||
                function.tipo != ValueType::FUNCTION || !function.funcao)
                invalid("build.on exige o evento progresso/progress e uma funcao");
            listener = factory(function.funcao);
            retained = function;
            return Value::semRetorno();
        }
        if (method == "compilar" || method == "compile") {
            ModuleUtils::quantidade(args, 0, 0, "build.compile");
            return compile();
        }
        return NativeObject::executarMetodo(method, args);
    }

private:
    struct Options {
        std::string parallel = "auto", profile = "release", target = "jls";
        bool incremental = true, cache = true;
    };

    void configure(const Value& value)
    {
        if (value.tipo != ValueType::OBJECT || !value.objeto)
            invalid("build.configure exige um objeto");
        auto next = options;
        std::set<std::string> keys;
        for (const auto& [raw, option] : value.objeto->itens()) {
            auto key = raw == "paralelo" ? "parallel" : raw == "perfil" ? "profile" : raw == "alvo" ? "target" : raw;
            if (!keys.insert(key).second)
                invalid("Opcao duplicada: " + key);
            if (key == "parallel") {
                if (option.tipo == ValueType::STRING && option.texto == "auto")
                    next.parallel = option.texto;
                else if (option.tipo == ValueType::NUMBER && option.numero >= 1 && option.numero <= 8 &&
                         std::floor(option.numero) == option.numero)
                    next.parallel = std::to_string(static_cast<unsigned>(option.numero));
                else
                    invalid("parallel exige auto ou um inteiro entre 1 e 8");
            } else if (key == "incremental" || key == "cache") {
                if (option.tipo != ValueType::BOOLEAN)
                    invalid(key + " deve ser booleano");
                (key == "incremental" ? next.incremental : next.cache) = option.booleano;
            } else if (key == "profile") {
                if (option.tipo != ValueType::STRING ||
                    (option.texto != "release" && option.texto != "debug" && option.texto != "development"))
                    invalid("profile exige release, debug ou development");
                next.profile = option.texto;
            } else if (key == "target") {
                if (option.tipo != ValueType::STRING ||
                    (option.texto != "jls" && option.texto != "jlshell" && option.texto != "jls_sqlite" && option.texto != "all"))
                    invalid("target exige jls, jlshell, jls_sqlite ou all");
                next.target = option.texto;
            } else {
                invalid("Opcao de build desconhecida: " + key);
            }
        }
        options = std::move(next);
    }

    Value compile()
    {
        static std::mutex active;
        std::unique_lock<std::mutex> lock(active, std::try_to_lock);
        if (!lock.owns_lock())
            invalid("Ja existe um build em andamento neste runtime");
        const auto selected = options;
        const auto callback = listener;
        // Keep the function alive even if the callback registers its successor.
        const auto callbackValue = retained;
        NativeBuild::Strings args{"run", "build", "--target", selected.target,
                                  "--profile", selected.profile, "--parallel", selected.parallel};
        if (!selected.incremental || !selected.cache)
            args.push_back("--clean");
        NativeBuild::ProgressObserver observer;
        if (callback) {
            observer = [&](std::size_t completed, std::size_t total, const auto& operation, const auto& task) {
                if (operation == "BUILD")
                    return;
                auto info = std::make_shared<Object>();
                const auto percentage = Value::fromNumber(100.0 * completed / total);
                info->definir("percentual", percentage);
                info->definir("percentage", percentage);
                info->definir("operacao", Value::fromString(operation));
                info->definir("tarefa", Value::fromString(task));
                callback({Value::fromOwnedObject(std::move(info))});
            };
        }
        const auto rc = NativeBuild::execute(args, false, [&](const auto& target, const auto& profile) {
            return NativeBuild::projectGraph(root, target, profile);
        }, observer);
        auto result = std::make_shared<Object>();
        result->definir("sucesso", Value::fromBoolean(rc == 0));
        result->definir("success", Value::fromBoolean(rc == 0));
        result->definir("codigo", Value::fromNumber(rc));
        result->definir("code", Value::fromNumber(rc));
        return Value::fromOwnedObject(std::move(result));
    }

    std::filesystem::path root;
    ModuleCallbackFactory factory;
    Options options;
    Callback listener;
    Value retained;
};
}

Module* BuildModule::criar(ModuleCallbackFactory callback)
{
    auto module = std::make_unique<Module>("build");
    module->definirNativo("detectar", [callback](const auto& args) {
        ModuleUtils::quantidade(args, 1, 1, "build.detect");
        const auto text = ModuleUtils::texto(args, 0, "build.detect");
        if (text.find('\0') != std::string::npos)
            invalid("Caminho do projeto invalido");
        auto root = std::filesystem::weakly_canonical(std::filesystem::u8path(text));
        if (!NativeBuild::hasProjectRecipe(root))
            invalid("build.detect exige a raiz do checkout oficial do JLScript");
        return Value::fromNative(std::make_shared<BuildProject>(std::move(root), callback));
    });
    module->definirAliasNativo("detect", "detectar");
    return module.release();
}

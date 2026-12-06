#include "std/time/time_module.hpp"
#include "runtime/time/civil_time.hpp"
#include "runtime/time/time_selector.hpp"
#include "diagnostics/runtime_error.hpp"

#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace {
    FunctionSpec nowSpec(const std::string & name) {
        FunctionSpec spec;
        spec.name = name;
        spec.parameters = {
            ParameterSpec("selector", {
                ValueType::NATIVE_OBJECT,
                ValueType::NULL_VALUE
                })
        };
        spec.parameters[0].optional(Value::null());
        spec.returns.types = {
            ValueType::OBJECT,
            ValueType::NUMBER
        };
        spec.documentation = "Sem argumento retorna a data/hora local. Com hr retorna a hora atual como numero inteiro de 0 a 23.";
        return spec;
    }

    Value agora(const std::vector < Value > & arguments, bool ingles) {
        // Contrato de tempo civil: retorna a hora local do sistema em um objeto
        // com campos numéricos. `agora` usa nomes PT-BR e `now`, nomes ingleses.
        const auto instante = std::chrono::system_clock::now();
        const auto epochMs = std::chrono::duration_cast < std::chrono::milliseconds >(instante.time_since_epoch()).count();
        auto result = jls::time::civilDate(epochMs, ingles);
        if (arguments[0].tipo == ValueType::NULL_VALUE) return result;
        const auto selector = std::dynamic_pointer_cast < jls::time::TimeSelector >(arguments[0].nativo);
        if (!selector)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Use o seletor nativo hr, sem aspas.",
            ingles?"time.now": "tempo.agora", "selector");
        switch (selector->field) {
            case jls::time::Field::Hour:
            return result.objeto->obter(ingles?"hour": "hora");
        }
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Seletor de tempo nao suportado.", "time");
    }

}

Module * TimeModule::criar(TimeRuntime & runtime, CallbackFactory criarCallback) {
    auto * modulo = new Module("tempo");
    modulo->definirNativo(nowSpec("agora"), [](const std::vector < Value > & argumentos) {
        return agora(argumentos, false);
        });
    modulo->definirNativo(nowSpec("now"), [](const std::vector < Value > & argumentos) {
        return agora(argumentos, true);
        });
    FunctionSpec formatted;
    formatted.name = "formatarHora";
    formatted.aliases = {
        "formatHour"
    };
    formatted.parameters = {
        ParameterSpec("pattern", {
            ValueType::STRING
            })
    };
    formatted.parameters[0].aliases = {
        "formato"
    };
    formatted.parameters[0].optional(Value::fromString(jls::time::defaultHourFormat));
    formatted.returns.types = {
        ValueType::STRING
    };
    formatted.documentation = "Hora local real: 09h05min03s. Padroes HH:mm:ss ou HH'h'mm'min'ss's'. Seletores de agora/now continuam numericos.";
    modulo->definirNativo(std::move(formatted), [](const std::vector < Value > & args) {
        const auto epoch = std::chrono::duration_cast < std::chrono::milliseconds >(std::chrono::system_clock::now().time_since_epoch()).count();
            return Value::fromString(jls::time::formatHour(epoch, args[0].texto));
        });

    const auto criarTimer = [& runtime, criarCallback](const std::vector < Value > & argumentos,
        bool repetitivo, const std::string & nome) {
        const auto ms = TimeRuntime::extrairDuracao(argumentos[0], nome);
        TimeRuntime::Callback callback = criarCallback(argumentos[1].funcao);
        auto timer = repetitivo
        ?runtime.cada(ms, callback)
        : runtime.depois(ms, callback);
        return Value::fromNative(timer);
    };

    FunctionSpec after;
    after.name = "depois";
    after.aliases = {
        "after"
    };
    after.parameters = {
        ParameterSpec("delay", {
            ValueType::NUMBER,
            ValueType::DURATION
            }),
        ParameterSpec("callback", {
            ValueType::FUNCTION
            })
    };
    after.returns.types = {
        ValueType::NATIVE_OBJECT
    };
    modulo->definirNativo(std::move(after), [criarTimer](const std::vector < Value > & args) {
        return criarTimer(args, false, "tempo.depois()");
        });
    FunctionSpec every;
    every.name = "cada";
    every.aliases = {
        "every"
    };
    every.parameters = {
        ParameterSpec("interval", {
            ValueType::NUMBER,
            ValueType::DURATION
            }),
        ParameterSpec("callback", {
            ValueType::FUNCTION
            })
    };
    every.returns.types = {
        ValueType::NATIVE_OBJECT
    };
    modulo->definirNativo(std::move(every), [criarTimer](const std::vector < Value > & args) {
        return criarTimer(args, true, "tempo.cada()");
        });
    return modulo;
}

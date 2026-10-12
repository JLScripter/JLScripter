#include "std/time/time_module.hpp"

#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace
{
    Value agora(bool ingles)
    {
        // Contrato de tempo civil: retorna a hora local do sistema em um objeto
        // com campos numéricos. `agora` usa nomes PT-BR e `now`, nomes ingleses.
        const auto instante = std::chrono::system_clock::now();
        const auto epochMs = std::chrono::duration_cast<std::chrono::milliseconds>(instante.time_since_epoch()).count();
        const std::time_t tempo = std::chrono::system_clock::to_time_t(instante);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &tempo);
#else
        localtime_r(&tempo, &local);
#endif

        auto *objeto = new Object();
        objeto->definir(ingles ? "year" : "ano", Value::fromNumber(local.tm_year + 1900));
        objeto->definir(ingles ? "month" : "mes", Value::fromNumber(local.tm_mon + 1));
        objeto->definir(ingles ? "day" : "dia", Value::fromNumber(local.tm_mday));
        objeto->definir(ingles ? "hour" : "hora", Value::fromNumber(local.tm_hour));
        objeto->definir(ingles ? "minute" : "minuto", Value::fromNumber(local.tm_min));
        objeto->definir(ingles ? "second" : "segundo", Value::fromNumber(local.tm_sec));
        objeto->definir(ingles ? "millisecond" : "milissegundo", Value::fromNumber(epochMs % 1000));

        std::ostringstream exibicao;
        exibicao << std::setfill('0');
        if (ingles)
        {
            exibicao << std::setw(4) << local.tm_year + 1900 << '-'
                     << std::setw(2) << local.tm_mon + 1 << '-'
                     << std::setw(2) << local.tm_mday;
        }
        else
        {
            exibicao << std::setw(2) << local.tm_mday << '/'
                     << std::setw(2) << local.tm_mon + 1 << '/'
                     << std::setw(4) << local.tm_year + 1900;
        }
        exibicao << ' ' << std::setw(2) << local.tm_hour << ':'
                 << std::setw(2) << local.tm_min << ':'
                 << std::setw(2) << local.tm_sec;
        objeto->definirRepresentacao(exibicao.str());
        return Value::fromObject(objeto);
    }

    void validarTimer(const std::vector<Value> &argumentos, const std::string &nome)
    {
        if (argumentos.size() != 2 || argumentos[1].tipo != ValueType::FUNCTION || !argumentos[1].funcao)
            throw std::runtime_error(nome + " espera uma duração e uma função de callback.");
    }
}

Module *TimeModule::criar(TimeRuntime &runtime, CallbackFactory criarCallback)
{
    auto *modulo = new Module("tempo");
    modulo->definirNativo("agora", [](const std::vector<Value> &argumentos)
                          {
        if (!argumentos.empty()) throw std::runtime_error("tempo.agora() não recebe argumentos.");
        return agora(false); });
    modulo->definirNativo("now", [](const std::vector<Value> &argumentos)
                          {
        if (!argumentos.empty()) throw std::runtime_error("time.now() does not receive arguments.");
        return agora(true); });

    const auto criarTimer = [&runtime, criarCallback](const std::vector<Value> &argumentos, bool repetitivo, const std::string &nome)
    {
        validarTimer(argumentos, nome);
        const auto ms = TimeRuntime::extrairDuracao(argumentos[0], nome);
        TimeRuntime::Callback callback = criarCallback(argumentos[1].funcao);
        auto timer = repetitivo
                         ? runtime.cada(ms, callback)
                         : runtime.depois(ms, callback);
        return Value::fromNative(timer);
    };

    modulo->definirNativo("depois", [criarTimer](const std::vector<Value> &args)
                          { return criarTimer(args, false, "tempo.depois()"); });
    modulo->definirNativo("after", [criarTimer](const std::vector<Value> &args)
                          { return criarTimer(args, false, "time.after()"); });
    modulo->definirNativo("cada", [criarTimer](const std::vector<Value> &args)
                          { return criarTimer(args, true, "tempo.cada()"); });
    modulo->definirNativo("every", [criarTimer](const std::vector<Value> &args)
                          { return criarTimer(args, true, "time.every()"); });
    return modulo;
}

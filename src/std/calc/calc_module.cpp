#include "std/calc/calc_module.hpp"
#include "std/calc/core/calc_engine.hpp"
#include "runtime/math/native_math.hpp"
#include "runtime/core/module.hpp"
Module *CalcModule::criar() {
    auto *calc = new Module("calc");
    NativeMath::registrar(calc);
    CalcEngine::registerFunctions(*calc);
    FunctionSpec info;
    info.name="info";
    info.aliases={"informacoes"};
    info.returns.types={ValueType::OBJECT};
    info.documentation="Descreve os recursos reais do Calc Engine 2.0.0-dev; complete=false registra que o escopo avancado ainda e parcial.";
    calc->definirNativo(std::move(info),[](const std::vector<Value>&){return CalcEngine().info();});
    return calc;
}

#include "std/image/image_module.hpp"

#include "std/image/image_object.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <memory>

Module *ImageModule::criar()
{
    auto *modulo = new Module("image");
    modulo->definirNativo("abrir", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "image.abrir");
        return Value::fromNative(std::make_shared<ImageObject>(ModuleUtils::texto(a, 0, "image.abrir")));
    });
    modulo->definirAliasNativo("open", "abrir");
    FunctionSpec spec;
    spec.name = "fromBytes";
    spec.aliases = {"deBytes"};
    spec.parameters = {ParameterSpec("data", {ValueType::BYTES})};
    spec.parameters[0].aliases = {"dados"};
    spec.returns.types = {ValueType::NATIVE_OBJECT};
    modulo->definirNativo(std::move(spec), [](const std::vector<Value>& args) {
        if (!args[0].bytes) throw JLRuntimeError(JLErrorCode::INTERNAL, "Buffer de imagem invalido.", "image.fromBytes");
        return Value::fromNative(std::make_shared<ImageObject>(args[0].bytes->data()));
    });
    return modulo;
}

#include "image_module.hpp"

#include "image_object.hpp"
#include "../common/module_utils.hpp"
#include "../../runtime/module.hpp"

#include <memory>

Module *ImageModule::criar()
{
    auto *modulo = new Module("image");
    modulo->definirNativo("abrir", [](const std::vector<Value> &a) {
        ModuleUtils::quantidade(a, 1, 1, "image.abrir");
        return Value::fromNative(std::make_shared<ImageObject>(ModuleUtils::texto(a, 0, "image.abrir")));
    });
    return modulo;
}

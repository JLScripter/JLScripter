#pragma once

class Module;
class Object;
class StyleObject;
#include <memory>

namespace StyleModule
{
Module *criar();
std::shared_ptr<StyleObject> criarEstilo(Object *source);
}

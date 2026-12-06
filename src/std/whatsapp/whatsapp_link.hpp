#pragma once

#include "runtime/core/module.hpp"
#include <functional>

namespace WhatsAppLink
{
using UrlOpener = std::function<void(const std::string &)>;
std::string normalizeNumber(const std::string& phone);
void registerMethods(Module &module, UrlOpener opener = {});
}

#pragma once
#include <string>
#include <vector>
class Module;
namespace NativeMath {
void registrar(Module *module);
Module &modulo();
std::vector<std::string> nomes();
bool existe(const std::string &name);
}

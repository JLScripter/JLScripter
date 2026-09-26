#pragma once

#include <cstdint>
#include <string>

class Duration
{
public:
    static bool unidadeValida(const std::string& unidade);
    static std::int64_t converterParaMilissegundos(double quantidade, const std::string& unidade);
    static std::string unidadeCanonica(const std::string& unidade);
};

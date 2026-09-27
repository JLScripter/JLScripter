#include "request.hpp"
#include <algorithm>
#include <cctype>

namespace
{
    std::string paraMinusculas(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }
} // namespace

std::string Request::header(const std::string &nome) const
{
    const std::string chave = paraMinusculas(nome);
    for (const auto &par : cabecalhos)
    {
        if (paraMinusculas(par.first) == chave)
            return par.second;
    }
    return "";
}

std::string Request::param(const std::string &nome) const
{
    const auto it = parametros.find(nome);
    return it == parametros.end() ? "" : it->second;
}

std::string Request::query(const std::string &nome) const
{
    const auto it = consulta.find(nome);
    return it == consulta.end() ? "" : it->second;
}

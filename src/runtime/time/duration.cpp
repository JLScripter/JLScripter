#include "runtime/time/duration.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace
{
    struct Unidade
    {
        const char *canonica;
        std::int64_t multiplicador;
    };

    const std::unordered_map<std::string, Unidade> &unidades()
    {
        static const std::unordered_map<std::string, Unidade> tabela = {
            {"milissegundo", {"millisecond", 1}},
            {"milissegundos", {"millisecond", 1}},
            {"millisecond", {"millisecond", 1}},
            {"milliseconds", {"millisecond", 1}},
            {"ms", {"millisecond", 1}},
            {"segundo", {"second", 1000}},
            {"segundos", {"second", 1000}},
            {"seg", {"second", 1000}},
            {"second", {"second", 1000}},
            {"seconds", {"second", 1000}},
            {"sec", {"second", 1000}},
            {"minuto", {"minute", 60000}},
            {"minutos", {"minute", 60000}},
            {"minute", {"minute", 60000}},
            {"minutes", {"minute", 60000}},
            {"min", {"minute", 60000}},
            {"hora", {"hour", 3600000}},
            {"horas", {"hour", 3600000}},
            {"hour", {"hour", 3600000}},
            {"hours", {"hour", 3600000}},
            {"hr", {"hour", 3600000}},
            {"hrs", {"hour", 3600000}},
            {"dia", {"day", 86400000}},
            {"dias", {"day", 86400000}},
            {"day", {"day", 86400000}},
            {"days", {"day", 86400000}},
        };
        return tabela;
    }
}

bool Duration::unidadeValida(const std::string &unidade)
{
    return unidades().count(unidade) != 0;
}

std::string Duration::unidadeCanonica(const std::string &unidade)
{
    const auto item = unidades().find(unidade);
    if (item == unidades().end())
        throw std::runtime_error("Unidade de tempo desconhecida: " + unidade + ".");
    return item->second.canonica;
}

std::int64_t Duration::converterParaMilissegundos(double quantidade, const std::string &unidade)
{
    const auto item = unidades().find(unidade);
    if (item == unidades().end())
        throw std::runtime_error("Unidade de tempo desconhecida: " + unidade + ".");
    if (!std::isfinite(quantidade))
        throw std::runtime_error("A duração precisa ser um número finito.");
    if (quantidade < 0)
        throw std::runtime_error("A duração não pode ser negativa.");

    const long double total = static_cast<long double>(quantidade) * item->second.multiplicador;
    if (total > static_cast<long double>(std::numeric_limits<std::int64_t>::max()))
        throw std::runtime_error("A duração informada é grande demais.");
    return static_cast<std::int64_t>(std::llround(total));
}

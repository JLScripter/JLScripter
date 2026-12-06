#include "runtime/core/list.hpp"
#include "runtime/core/value.hpp"

#include <algorithm>
#include <stdexcept>
#include <cmath>
#include "diagnostics/runtime_error.hpp"

List::List()
{
}

// adicionar no final
void List::adicionar(const Value& valor)
{
    valores.push_back(valor);
}

// remover último elemento
void List::remover()
{
    if (!valores.empty())
    {
        valores.pop_back();
    }
}

// inserir em posição
void List::inserir(
    int indice,
    const Value& valor)
{
    if (indice < 0 ||
        static_cast<size_t>(indice) > valores.size())
    {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ListIndexError: indice fora da lista.", "list.insert");
    }

    valores.insert(
        valores.begin() + indice,
        valor);
}

// remover por posição
void List::removerEm(int indice)
{
    if (indice < 0 ||
        static_cast<size_t>(indice) >= valores.size())
    {
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "ListIndexError: indice fora da lista.", "list.removeAt");
    }

    valores.erase(
        valores.begin() + indice);
}

// quantidade
int List::tamanho()
{
    return static_cast<int>(valores.size());
}

// apagar tudo
void List::limpar()
{
    valores.clear();
}

// existe
bool List::contem(const Value& valor)
{
    for (const auto& v : valores)
    {
        if (v == valor)
        {
            return true;
        }
    }

    return false;
}

// índice
int List::indiceDe(const Value& valor)
{
    for (int i = 0; i < static_cast<int>(valores.size()); i++)
    {
        if (valores[i] == valor)
        {
            return i;
        }
    }

    return -1;
}

// inverter
void List::inverter()
{
    std::reverse(
        valores.begin(),
        valores.end());
}

// ordenar
void List::ordenar()
{
    for (const auto& value : valores)
        if ((value.tipo != ValueType::NUMBER && value.tipo != ValueType::STRING) ||
            value.tipo != valores.front().tipo ||
            (value.tipo == ValueType::NUMBER && !std::isfinite(value.numero)))
            throw JLRuntimeError(JLErrorCode::TYPE, "ListTypeError: ordenacao exige numeros finitos ou textos homogeneos.", "list.sort");
    std::stable_sort(
        valores.begin(),
        valores.end(),
        [](const Value& a,
           const Value& b)
        {
            return a.tipo == ValueType::STRING ? a.texto < b.texto : a.numero < b.numero;
        });
}

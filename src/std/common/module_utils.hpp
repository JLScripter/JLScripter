#pragma once

#include "../../runtime/list.hpp"
#include "../../runtime/object.hpp"
#include "../../runtime/value.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace ModuleUtils
{
inline void quantidade(const std::vector<Value> &argumentos, std::size_t minimo,
                       std::size_t maximo, const std::string &funcao)
{
    if (argumentos.size() < minimo || argumentos.size() > maximo)
        throw std::runtime_error("ArgumentError: #" + funcao + " espera de " +
                                 std::to_string(minimo) + " a " +
                                 std::to_string(maximo) + " argumento(s).");
}

inline std::string texto(const std::vector<Value> &argumentos, std::size_t indice,
                         const std::string &funcao)
{
    if (indice >= argumentos.size() || argumentos[indice].tipo != ValueType::STRING)
        throw std::runtime_error("ArgumentError: #" + funcao + " exige texto no argumento " +
                                 std::to_string(indice + 1) + ".");
    return argumentos[indice].texto;
}

inline double numero(const std::vector<Value> &argumentos, std::size_t indice,
                     const std::string &funcao)
{
    if (indice >= argumentos.size() || argumentos[indice].tipo != ValueType::NUMBER)
        throw std::runtime_error("ArgumentError: #" + funcao + " exige número no argumento " +
                                 std::to_string(indice + 1) + ".");
    return argumentos[indice].numero;
}

inline std::string serializar(const Value &valor)
{
    return valor.tipo == ValueType::STRING ? valor.texto : valor.toJson();
}

inline std::string opcaoTexto(const Value &opcoes, const std::string &chave,
                              const std::string &padrao, const std::string &funcao)
{
    if (opcoes.tipo == ValueType::NULL_VALUE)
        return padrao;
    if (opcoes.tipo != ValueType::OBJECT || !opcoes.objeto)
        throw std::runtime_error("ArgumentError: #" + funcao + " exige um objeto de opções.");
    if (!opcoes.objeto->existe(chave))
        return padrao;
    Value valor = opcoes.objeto->obter(chave);
    if (valor.tipo != ValueType::STRING)
        throw std::runtime_error("ArgumentError: a opção '" + chave + "' de #" + funcao +
                                 " deve ser texto.");
    return valor.texto;
}
}

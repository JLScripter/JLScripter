#pragma once

#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/value.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/function_spec.hpp"
#include "diagnostics/runtime_error.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace ModuleUtils {
    // Binary backend buffer, never an implicit conversion visible in JLScript.
    inline std::string dadosBrutos(const Value & valor, const std::string & funcao) {
        NativeValidation::parameter(valor, ParameterSpec("data", {
            ValueType::STRING,
            ValueType::BYTES
            }), funcao);
        if (valor.tipo == ValueType::STRING)
        return valor.texto;
        if (!valor.bytes)
        throw JLRuntimeError(JLErrorCode::INTERNAL, "Buffer binario invalido.", funcao);
        const auto & dados = valor.bytes->data();
        return std::string(dados.begin(), dados.end());
    }

    inline void quantidade(const std::vector < Value > & argumentos, std::size_t minimo,
        std::size_t maximo, const std::string & funcao) {
        NativeValidation::count(argumentos.size(), minimo, maximo, funcao);
    }

    inline std::string texto(const std::vector < Value > & argumentos, std::size_t indice,
        const std::string & funcao) {
        if (indice >= argumentos.size())
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Argumento obrigatorio ausente.", funcao,
            std::to_string(indice + 1), "STRING", "MISSING");
        NativeValidation::parameter(argumentos[indice], ParameterSpec(std::to_string(indice + 1), {
            ValueType::STRING
            }), funcao);
        return argumentos[indice].texto;
    }

    inline double numero(const std::vector < Value > & argumentos, std::size_t indice,
        const std::string & funcao) {
        if (indice >= argumentos.size())
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Argumento obrigatorio ausente.", funcao,
            std::to_string(indice + 1), "NUMBER", "MISSING");
        NativeValidation::parameter(argumentos[indice], ParameterSpec(std::to_string(indice + 1), {
            ValueType::NUMBER
            }), funcao);
        return argumentos[indice].numero;
    }

    inline std::string serializar(const Value & valor) {
        return valor.tipo == ValueType::STRING?valor.texto: valor.toJson();
    }

    inline std::string opcaoTexto(const Value & opcoes, const std::string & chave,
        const std::string & padrao, const std::string & funcao) {
        if (opcoes.tipo == ValueType::NULL_VALUE)
        return padrao;
        if (opcoes.tipo != ValueType::OBJECT ||!opcoes.objeto)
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

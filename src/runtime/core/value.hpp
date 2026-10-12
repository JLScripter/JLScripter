#pragma once

#include <string>
#include <memory>
#include <cstdint>
#include <vector>
#include "runtime/core/style_length.hpp"

class Object;
class Function;
class Module;
class List;
class NativeObject;
class ByteBuffer;

enum class ValueType
{
    NULL_VALUE,

    NUMBER,
    DURATION,
    STYLE_LENGTH,
    STRING,
    BOOLEAN,

    // Resultado de funcao que terminou sem "retorne" explicito.
    // Diferente de NULL_VALUE: nao deve ser exibido por mostrar().
    VOID,

    LISTA,

    OBJECT,
    FUNCTION,
    MODULE,
    NATIVE_OBJECT,
    BYTES
};

class Value
{
public:
    ValueType tipo;

    double numero;
    std::int64_t duracaoMs;
    StyleLength comprimento;
    std::string texto;
    bool booleano;

    Object *objeto;
    Function *funcao;
    std::shared_ptr<Function> funcaoRetida;
    Module *modulo;
    List *lista;
    std::shared_ptr<NativeObject> nativo;
    std::shared_ptr<ByteBuffer> bytes;

    Value();

    //=========================
    // Valores primitivos
    //=========================

    static Value null();

    // Valor de funcao que terminou sem retorno explicito ("sem retorno").
    static Value semRetorno();

    static Value fromNumber(
        double valor);

    static Value fromDuration(std::int64_t milissegundos);
    static Value fromStyleLength(double valor, StyleUnit unidade);

    static Value fromString(
        const std::string &valor);

    static Value fromBoolean(
        bool valor);

    static Value fromLista(
        List *valor);
    //=========================
    // Objetos do runtime
    //=========================

    static Value fromObject(
        Object *valor);

    static Value fromFunction(
        Function *valor);

    static Value fromModule(
        Module *valor);

    static Value fromNative(
        std::shared_ptr<NativeObject> valor);
    static Value fromBytes(std::vector<std::uint8_t> valor);

    //=========================

    bool verdadeiro() const;

    std::string toString() const;
    std::string toJson() const;

    bool operator==(const Value &outro) const;
};

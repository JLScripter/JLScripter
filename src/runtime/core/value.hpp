#pragma once

#include <string>
#include <memory>
#include <cstdint>
#include <vector>
#include "runtime/core/style_length.hpp"
#include "runtime/core/color_value.hpp"

class Object;
class Function;
class Module;
class List;
class NativeObject;
class ByteBuffer;
class StyleMetadata;

enum class ValueType
{
    NULL_VALUE,

    NUMBER,
    DURATION,
    STYLE_LENGTH,
    COLOR,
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
    ColorValue cor;
    std::string texto;
    bool booleano;

    Object *objeto;
    std::shared_ptr<Object> objetoRetido;
    Function *funcao;
    std::shared_ptr<Function> funcaoRetida;
    Module *modulo;
    List *lista;
    // Explicit ownership for newly produced lists; legacy borrowed factories
    // remain compatible (notably JsonDocument's manual object graph cleanup).
    std::shared_ptr<List> listaRetida;
    std::shared_ptr<NativeObject> nativo;
    std::shared_ptr<ByteBuffer> bytes;
    std::shared_ptr<const StyleMetadata> style;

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
    static Value fromColor(ColorValue valor);

    static Value fromString(
        const std::string &valor);

    static Value fromBoolean(
        bool valor);

    static Value fromLista(
        List *valor);
    static Value fromOwnedLista(std::shared_ptr<List> valor);
    //=========================
    // Objetos do runtime
    //=========================

    static Value fromObject(
        Object *valor);
    static Value fromOwnedObject(std::shared_ptr<Object> valor);

    static Value fromFunction(
        Function *valor);
    static Value fromOwnedFunction(std::shared_ptr<Function> valor);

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

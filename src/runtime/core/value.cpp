#include "runtime/core/value.hpp"

#include "runtime/core/object.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "std/style/style_metadata.hpp"

#include <sstream>
#include <iomanip>
#include <cmath>
#include "diagnostics/runtime_error.hpp"

namespace
{
// Member/index assignment makes cyclic graphs possible. Bound recursive
// formatting even for graphs coming from native modules, before C++ stack overflow.
struct FormatDepth
{
    static thread_local unsigned depth;
    FormatDepth()
    {
        if (depth >= 128) throw JLRuntimeError(JLErrorCode::TYPE,
            "CollectionCycleError: estrutura ciclica ou acima de 128 niveis ao formatar.", "Value.format");
        ++depth;
    }
    ~FormatDepth() { --depth; }
};
thread_local unsigned FormatDepth::depth = 0;
std::string escaparJson(const std::string& texto)
{
    std::string resultado;
    for (char caractere : texto)
    {
        const auto byte = static_cast<unsigned char>(caractere);
        if (caractere == '\\' || caractere == '"') { resultado += '\\'; resultado += caractere; }
        else if (byte < 0x20)
        {
            const char* hex = "0123456789abcdef";
            resultado += "\\u00"; resultado += hex[byte >> 4]; resultado += hex[byte & 15];
        }
        else resultado += caractere;
    }
    return resultado;
}

// Exibe numeros com precisao real (double), sem zeros a direita e sem
// notacao cientifica para valores grandes "legiveis". Antes, o ostream
// padrao truncava em 6 digitos (10/3 -> "3.33333") e emitia "1e+16"
// para valores inteiros grandes.
std::string formatarNumero(double valor)
{
    if (std::isnan(valor)) return "nan";
    if (std::isinf(valor)) return valor < 0 ? "-inf" : "inf";

    std::ostringstream ss;
    ss << std::setprecision(15) << valor;
    std::string resultado = ss.str();

    const bool cientifico = resultado.find('e') != std::string::npos ||
                            resultado.find('E') != std::string::npos;
    if (cientifico)
    {
        const double absoluto = std::fabs(valor);
        if (absoluto >= 1e-9 && absoluto < 1e21)
        {
            std::ostringstream fx;
            fx << std::fixed << std::setprecision(15) << valor;
            resultado = fx.str();
        }
    }

    const auto expoente = resultado.find_first_of("eE");
    const std::string sufixo = expoente == std::string::npos ? "" : resultado.substr(expoente);
    if (expoente != std::string::npos)
        resultado.resize(expoente);
    if (resultado.find('.') != std::string::npos)
    {
        while (!resultado.empty() && resultado.back() == '0') resultado.pop_back();
        if (!resultado.empty() && resultado.back() == '.') resultado.pop_back();
    }
    return resultado + sufixo;
}
}

Value::Value()
{
    tipo = ValueType::NULL_VALUE;

    numero = 0.0;
    duracaoMs = 0;
    booleano = false;

    objeto = nullptr;
    funcao = nullptr;
    modulo = nullptr;
    lista = nullptr;
}

Value Value::null()
{
    return Value();
}

Value Value::semRetorno()
{
    Value v;
    v.tipo = ValueType::VOID;
    return v;
}

Value Value::fromNumber(double valor)
{
    Value v;

    v.tipo = ValueType::NUMBER;
    v.numero = valor;

    return v;
}

Value Value::fromString(const std::string &valor)
{
    Value v;

    v.tipo = ValueType::STRING;
    v.texto = valor;

    return v;
}

Value Value::fromBoolean(bool valor)
{
    Value v;

    v.tipo = ValueType::BOOLEAN;
    v.booleano = valor;

    return v;
}

Value Value::fromLista(List *valor)
{
    Value v;

    v.tipo = ValueType::LISTA;
    v.lista = valor;

    return v;
}

Value Value::fromOwnedLista(std::shared_ptr<List> valor)
{
    Value result;
    result.tipo = ValueType::LISTA;
    result.listaRetida = std::move(valor);
    result.lista = result.listaRetida.get();
    return result;
}

Value Value::fromObject(Object *valor)
{
    Value v;

    v.tipo = ValueType::OBJECT;
    v.objeto = valor;

    return v;
}

Value Value::fromOwnedObject(std::shared_ptr<Object> valor)
{
    Value result;
    result.tipo = ValueType::OBJECT;
    result.objetoRetido = std::move(valor);
    result.objeto = result.objetoRetido.get();
    return result;
}

Value Value::fromFunction(Function *valor)
{
    return fromOwnedFunction(std::shared_ptr<Function>(valor));
}

Value Value::fromOwnedFunction(std::shared_ptr<Function> valor)
{
    Value v;

    v.tipo = ValueType::FUNCTION;
    v.funcaoRetida = std::move(valor);
    v.funcao = v.funcaoRetida.get();

    return v;
}

Value Value::fromModule(Module *valor)
{
    Value v;

    v.tipo = ValueType::MODULE;
    v.modulo = valor;

    return v;
}

Value Value::fromNative(std::shared_ptr<NativeObject> valor)
{
    Value v;
    v.tipo = ValueType::NATIVE_OBJECT;
    v.nativo = std::move(valor);
    return v;
}

Value Value::fromBytes(std::vector<std::uint8_t> valor)
{
    Value v;
    v.tipo = ValueType::BYTES;
    v.bytes = std::make_shared<ByteBuffer>(std::move(valor));
    return v;
}

Value Value::fromDuration(std::int64_t milissegundos)
{
    Value v;
    v.tipo = ValueType::DURATION;
    v.duracaoMs = milissegundos;
    return v;
}

Value Value::fromStyleLength(double valor, StyleUnit unidade)
{
    Value v;
    v.tipo = ValueType::STYLE_LENGTH;
    v.comprimento = {valor, unidade};
    return v;
}

Value Value::fromColor(ColorValue valor)
{
    Value v;
    v.tipo = ValueType::COLOR;
    v.cor = valor;
    return v;
}

bool Value::verdadeiro() const
{
    switch (tipo)
    {
    case ValueType::NUMBER:
        return numero != 0.0;

    case ValueType::DURATION:
        return duracaoMs != 0;
    case ValueType::STYLE_LENGTH:
        return comprimento.value != 0;
    case ValueType::COLOR:
        return cor.alpha != 0;

    case ValueType::STRING:
        return !texto.empty();
    case ValueType::BYTES:
        return bytes && !bytes->data().empty();

    case ValueType::BOOLEAN:
        return booleano;

    case ValueType::OBJECT:
        return objeto != nullptr;

    case ValueType::FUNCTION:
        return funcao != nullptr;

    case ValueType::MODULE:
        return modulo != nullptr;

    case ValueType::NATIVE_OBJECT:
        return nativo != nullptr;

    default:
        return false;
    }
}

std::string Value::toString() const
{
    FormatDepth guard;
    switch (tipo)
    {
    case ValueType::NUMBER:
        return formatarNumero(numero);

    case ValueType::DURATION:
        return std::to_string(duracaoMs) + " ms";
    case ValueType::STYLE_LENGTH:
        return formatarNumero(comprimento.value) + styleUnitName(comprimento.unit);
    case ValueType::COLOR:
        return cor.toHex();

    case ValueType::STRING:
        return texto;

    case ValueType::BOOLEAN:
        return booleano ? "true" : "false";

    case ValueType::VOID:
        return "";

    case ValueType::OBJECT:
        return objeto && objeto->possuiRepresentacao()
            ? objeto->representacao()
            : toJson();

    case ValueType::FUNCTION:
        return "[Function]";

    case ValueType::MODULE:
        return "[Module]";

    case ValueType::NATIVE_OBJECT:
        return nativo ? nativo->representar() : "[Native]";
    case ValueType::BYTES:
        return bytes ? bytes->representar() : "[Bytes: 0]";

    case ValueType::LISTA:
    {
        if (lista == nullptr)
            return "[]";

        std::string resultado = "[";

        for (size_t i = 0; i < lista->valores.size(); i++)
        {
            resultado += lista->valores[i].toString();

            if (i < lista->valores.size() - 1)
                resultado += ", ";
        }

        resultado += "]";

        return resultado;
    }

    default:
        return "null";
    }
}

std::string Value::toJson() const
{
    FormatDepth guard;
    switch (tipo)
    {
    case ValueType::NULL_VALUE:
        return "null";
    case ValueType::NUMBER:
        return toString();
    case ValueType::DURATION:
        return std::to_string(duracaoMs);
    case ValueType::STYLE_LENGTH:
        return "\"" + toString() + "\"";
    case ValueType::COLOR:
        return "\"" + cor.toHex() + "\"";
    case ValueType::BOOLEAN:
        return booleano ? "true" : "false";
    case ValueType::STRING:
        return "\"" + escaparJson(texto) + "\"";
    case ValueType::OBJECT:
    {
        if (!objeto) return "null";
        std::string resultado = "{";
        bool primeiro = true;
        for (const auto& chave : objeto->ordem())
        {
            const auto item = objeto->itens().find(chave);
            if (item == objeto->itens().end()) continue;
            if (!primeiro) resultado += ",";
            resultado += "\"" + escaparJson(item->first) + "\":" + item->second.toJson();
            primeiro = false;
        }
        return resultado + "}";
    }
    case ValueType::LISTA:
    {
        if (!lista) return "[]";
        std::string resultado = "[";
        for (size_t i = 0; i < lista->valores.size(); ++i)
        {
            if (i != 0) resultado += ",";
            resultado += lista->valores[i].toJson();
        }
        return resultado + "]";
    }
    case ValueType::NATIVE_OBJECT:
        return nativo ? nativo->paraJson() : "null";
    case ValueType::BYTES:
        return bytes ? bytes->paraJson() : ByteBuffer({}).paraJson();
    default:
        return "null";
    }
}

    bool Value::operator==(const Value &outro) const
    {
        if (tipo != outro.tipo)
        {
            return false;
        }

        switch (tipo)
        {
        case ValueType::VOID:
            return true;

        case ValueType::NULL_VALUE:
            return true;

        case ValueType::NUMBER:
            return numero == outro.numero;

        case ValueType::DURATION:
            return duracaoMs == outro.duracaoMs;
        case ValueType::STYLE_LENGTH:
            return comprimento.value == outro.comprimento.value && comprimento.unit == outro.comprimento.unit;

        case ValueType::COLOR:
            return cor == outro.cor;

        case ValueType::STRING:
            return texto == outro.texto;

        case ValueType::BOOLEAN:
            return booleano == outro.booleano;

        case ValueType::LISTA:
            return lista == outro.lista;

        case ValueType::OBJECT:
            return objeto == outro.objeto;

        case ValueType::FUNCTION:
            return funcao == outro.funcao;

        case ValueType::MODULE:
            return modulo == outro.modulo;

        case ValueType::NATIVE_OBJECT:
            return nativo == outro.nativo;
        case ValueType::BYTES:
            return bytes == outro.bytes || (bytes && outro.bytes && bytes->data() == outro.bytes->data());
        }

        return false;
    };

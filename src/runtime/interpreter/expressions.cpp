#include "runtime/interpreter/interpreter.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/time/duration.hpp"
#include "runtime/collections/collection_methods.hpp"
#include <cmath>
#include <cstdint>
#include <stdexcept>

static const char *nomeTipo(ValueType tipo)
{
    switch (tipo)
    {
    case ValueType::NULL_VALUE:
        return "null";
    case ValueType::VOID:
        return "sem retorno";
    case ValueType::NUMBER:
        return "numero";
    case ValueType::DURATION:
        return "duracao";
    case ValueType::STYLE_LENGTH:
        return "medida de estilo";
    case ValueType::COLOR:
        return "cor";
    case ValueType::STRING:
        return "texto";
    case ValueType::BOOLEAN:
        return "booleano";
    case ValueType::LISTA:
        return "lista";
    case ValueType::OBJECT:
        return "objeto";
    case ValueType::FUNCTION:
        return "funcao";
    case ValueType::MODULE:
        return "modulo";
    case ValueType::NATIVE_OBJECT:
        return "nativo";
    case ValueType::BYTES:
        return "bytes";
    }
    return "desconhecido";
}

// Operacoes aritmeticas e de comparacao so aceitam numeros. Antes, valores
// de outro tipo eram usados como 0.0 silenciosamente ("abc" - 2 dava -2).
static double exigirNumero(const Value &valor, const char *operador)
{
    if (valor.tipo != ValueType::NUMBER)
        throw JLRuntimeError(JLErrorCode::TYPE,
            std::string("Operador '") + operador + "' espera numeros, mas recebeu " + nomeTipo(valor.tipo) + ".",
            std::string("operator") + operador);
    return valor.numero;
}

Value Interpreter::visitarUnary(
    UnaryNode *node)
{

    // ==========================
    // ++
    // ==========================

    if (node->operador == "++")
    {
        if (node->expressao->tipo != NodeType::IDENTIFIER)
        {
            throw std::runtime_error(
                "++ precisa de uma variavel.");
        }

        IdentifierNode *id =
            static_cast<IdentifierNode *>(node->expressao);

        Value valor =
            escopoAtual->obter(id->nome);

        valor.numero = exigirNumero(valor, "++") + 1;

        escopoAtual->atribuir(
            id->nome,
            valor);

        return valor;
    }

    // ==========================
    // --
    // ==========================

    if (node->operador == "--")
    {
        if (node->expressao->tipo != NodeType::IDENTIFIER)
        {
            throw std::runtime_error(
                "-- precisa de uma variavel.");
        }

        IdentifierNode *id =
            static_cast<IdentifierNode *>(node->expressao);

        Value valor =
            escopoAtual->obter(id->nome);

        valor.numero = exigirNumero(valor, "--") - 1;

        escopoAtual->atribuir(
            id->nome,
            valor);

        return valor;
    }

    // ==========================
    // Restante
    // ==========================

    Value valor =
        visitar(node->expressao);

    if (node->operador == "-")
    {
        return Value::fromNumber(
            -exigirNumero(valor, "-"));
    }

    if (node->operador == "+")
    {
        return valor;
    }

    if (node->operador == "!")
    {
        return Value::fromBoolean(
            !valor.verdadeiro());
    }

    throw std::runtime_error(
        "Operador unario invalido: " +
        node->operador);
}

Value Interpreter::visitarBinary(
    BinaryNode *node)
{

    // =============================
    // ATRIBUIÇÃO
    // =============================

    if (node->operador == "=")
    {

        if (node->esquerda->tipo == NodeType::IDENTIFIER)
        {
            auto* id = static_cast<IdentifierNode*>(node->esquerda);
            const auto value = visitar(node->direita);
            escopoAtual->atribuir(id->nome, value);
            return value;
        }
        Value receiver, key;
        if (node->esquerda->tipo == NodeType::MEMBER)
        {
            auto* member = static_cast<MemberNode*>(node->esquerda);
            receiver = visitar(member->objeto);
            key = Value::fromString(member->nome);
            if (receiver.tipo != ValueType::OBJECT)
                throw JLRuntimeError(JLErrorCode::TYPE, "MemberTypeError: atribuicao de propriedade exige objeto.", "assignment");
        }
        else if (node->esquerda->tipo == NodeType::INDEX)
        {
            auto* access = static_cast<IndexNode*>(node->esquerda);
            receiver = visitar(access->objeto);
            key = visitar(access->indice);
        }
        else throw JLRuntimeError(JLErrorCode::SYNTAX, "Destino invalido de atribuicao.", "assignment");
        const auto value = visitar(node->direita);
        Collections::assign(receiver, key, value);
        return value;
    }

    // =============================
    // Logical operators evaluate their right operand only when necessary.
    // =============================

    Value esquerda =
        visitar(node->esquerda);

    if (node->operador == "&&")
        return Value::fromBoolean(esquerda.verdadeiro() && visitar(node->direita).verdadeiro());
    if (node->operador == "||")
        return Value::fromBoolean(esquerda.verdadeiro() || visitar(node->direita).verdadeiro());

    Value direita =
        visitar(node->direita);

    if (node->operador == "<<<" || node->operador == ">>>")
    {
        const double value = exigirNumero(esquerda, node->operador.c_str());
        const double amount = exigirNumero(direita, node->operador.c_str());
        if (!std::isfinite(value) || value < 0 || value > 4294967295.0 || std::floor(value) != value ||
            !std::isfinite(amount) || amount < 0 || amount > 31 || std::floor(amount) != amount)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                "ShiftRangeError: deslocamento exige inteiro de 0 a 4294967295 e quantidade de 0 a 31.", "shift");
        const auto bits = static_cast<std::uint32_t>(value);
        const auto shift = static_cast<unsigned>(amount);
        const std::uint32_t result = node->operador == "<<<" ? static_cast<std::uint32_t>(bits << shift) : bits >> shift;
        return Value::fromNumber(static_cast<double>(result));
    }

    // =============================
    // SOMA
    // =============================

    if (node->operador == "+")
    {
        if (esquerda.tipo == ValueType::BYTES || direita.tipo == ValueType::BYTES)
            throw JLRuntimeError(JLErrorCode::TYPE, "BYTES exige conversao explicita antes de concatenar.",
                "operator+", "operand", "NUMBER | STRING", "BYTES", {}, "Use toString(encoding), toHex() ou toBase64().");
        if (
            esquerda.tipo == ValueType::STRING ||
            direita.tipo == ValueType::STRING)
        {
            return Value::fromString(
                valorParaTexto(esquerda) +
                valorParaTexto(direita));
        }

        return Value::fromNumber(
            exigirNumero(esquerda, "+") +
            exigirNumero(direita, "+"));
    }
    if (node->operador == "-")
    {
        return Value::fromNumber(
            exigirNumero(esquerda, "-") -
            exigirNumero(direita, "-"));
    }
    if (node->operador == "*")
    {
        return Value::fromNumber(
            exigirNumero(esquerda, "*") *
            exigirNumero(direita, "*"));
    }
    if (node->operador == "/")
    {

        const double divisor = exigirNumero(direita, "/");
        if (divisor == 0)
        {
            throw std::runtime_error(
                "Divisao por zero");
        }

        return Value::fromNumber(
            exigirNumero(esquerda, "/") /
            divisor);
    }
    if (node->operador == "%")
    {
        const double divisor = exigirNumero(direita, "%");
        if (divisor == 0)
        {
            throw std::runtime_error(
                "Divisao por zero");
        }

        return Value::fromNumber(
            fmod(
                exigirNumero(esquerda, "%"),
                divisor));
    }
    if (node->operador == ">")
        return Value::fromBoolean(
            exigirNumero(esquerda, ">") >
            exigirNumero(direita, ">"));

    if (node->operador == "<")
        return Value::fromBoolean(
            exigirNumero(esquerda, "<") <
            exigirNumero(direita, "<"));

    if (node->operador == ">=")
        return Value::fromBoolean(
            exigirNumero(esquerda, ">=") >=
            exigirNumero(direita, ">="));

    if (node->operador == "<=")
        return Value::fromBoolean(
            exigirNumero(esquerda, "<=") <=
            exigirNumero(direita, "<="));
    if (node->operador == "==")
    {

        if (esquerda.tipo != direita.tipo)
            return Value::fromBoolean(false);

        switch (esquerda.tipo)
        {

        case ValueType::NUMBER:
            return Value::fromBoolean(
                esquerda.numero ==
                direita.numero);

        case ValueType::DURATION:
            return Value::fromBoolean(esquerda.duracaoMs == direita.duracaoMs);
        case ValueType::COLOR:
            return Value::fromBoolean(esquerda.cor == direita.cor);
        case ValueType::BYTES:
        case ValueType::NATIVE_OBJECT:
            return Value::fromBoolean(esquerda == direita);

        case ValueType::STRING:
            return Value::fromBoolean(
                esquerda.texto ==
                direita.texto);

        case ValueType::BOOLEAN:
            return Value::fromBoolean(
                esquerda.booleano ==
                direita.booleano);

        case ValueType::NULL_VALUE:
            return Value::fromBoolean(true);

        default:
            return Value::fromBoolean(false);
        }
    }
    if (node->operador == "!=")
    {

        if (esquerda.tipo != direita.tipo)
            return Value::fromBoolean(true);

        switch (esquerda.tipo)
        {

        case ValueType::NUMBER:
            return Value::fromBoolean(
                esquerda.numero !=
                direita.numero);

        case ValueType::DURATION:
            return Value::fromBoolean(esquerda.duracaoMs != direita.duracaoMs);
        case ValueType::COLOR:
            return Value::fromBoolean(!(esquerda.cor == direita.cor));
        case ValueType::BYTES:
        case ValueType::NATIVE_OBJECT:
            return Value::fromBoolean(!(esquerda == direita));

        case ValueType::STRING:
            return Value::fromBoolean(
                esquerda.texto !=
                direita.texto);

        case ValueType::BOOLEAN:
            return Value::fromBoolean(
                esquerda.booleano !=
                direita.booleano);

        case ValueType::NULL_VALUE:
            return Value::fromBoolean(false);

        default:
            return Value::fromBoolean(true);
        }
    }
    throw std::runtime_error(
        "Operador invalido: " +
        node->operador);
}
Value Interpreter::visitarNumber(NumberNode *node)
{
    return Value::fromNumber(node->valor);
}
Value Interpreter::visitarColor(ColorNode *node)
{
    ColorValue color;
    if (!ColorValue::parseHex(node->valor, color))
        throw JLRuntimeError(JLErrorCode::SYNTAX, "ColorSyntaxError: literal de cor invalido '" + node->valor + "'.", "color.literal");
    return Value::fromColor(color);
}
// STRING
Value Interpreter::visitarString(StringNode *node)
{
    return Value::fromString(node->valor);
}
// BOOLEAN
Value Interpreter::visitarBoolean(BooleanNode *node)
{
    return Value::fromBoolean(node->valor);
}
// LISTA
Value Interpreter::visitarList(ListNode *node)
{
    List *lista = new List();

    for (ASTNode *elemento : node->elementos)
    {
        lista->adicionar(
            visitar(elemento));
    }

    return Value::fromLista(lista);
}

Value Interpreter::visitarDuration(DurationNode *node)
{
    const Value quantidade = visitar(node->quantidade);
    if (quantidade.tipo != ValueType::NUMBER)
        throw std::runtime_error("A quantidade da duração precisa ser numérica.");
    return Value::fromDuration(Duration::converterParaMilissegundos(quantidade.numero, node->unidade));
}

Value Interpreter::visitarObject(ObjectNode *node)
{
    auto *objeto = new Object();
    for (const auto &propriedade : node->propriedades)
        objeto->definir(propriedade.first, visitar(propriedade.second));
    return Value::fromObject(objeto);
}
// INDEX
Value Interpreter::visitarIndex(
    IndexNode *node)
{
    Value objeto =
        visitar(node->objeto);

    Value indice =
        visitar(node->indice);

    return Collections::at(objeto, indice);
}
// METHODCALL
Value Interpreter::visitarNull(NullNode *)
{
    return Value::null();
}

Value Interpreter::visitarIdentifier(IdentifierNode *node)
{
    if (!escopoAtual->existe(node->nome) &&
        (node->nome == "int" || node->nome == "float" || node->nome == "str" || node->nome == "bool"))
        return Value::fromString(node->nome);
    if (!escopoAtual->existe(node->nome))
    {
        ColorValue color;
        if (ColorValue::named(node->nome, color)) return Value::fromColor(color);
    }
    return escopoAtual->obter(node->nome);
}

Value Interpreter::visitarVariable(VariableNode *node)
{
    Value valor = visitar(node->valor);

    //============================
    // Validação do tipo lista
    //============================
    if (node->palavra == "lista")
    {
        if (valor.tipo != ValueType::LISTA)
        {
            throw std::runtime_error(
                "Uma variável do tipo 'lista' deve receber uma lista [1,2,3,4,5].");
        }
    }

    escopoAtual->definir(
        node->nome,
        valor);

    return valor;
}

std::string Interpreter::valorParaTexto(Value valor)
{
    return valor.toString();
}


#include "runtime/interpreter/interpreter.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/time/duration.hpp"
#include <cmath>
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
        throw std::runtime_error(
            std::string("Operador '") + operador + "' espera numeros, mas recebeu " + nomeTipo(valor.tipo) + ".");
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

        valor.numero++;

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

        valor.numero--;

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

        if (node->esquerda->tipo != NodeType::IDENTIFIER)
        {
            throw std::runtime_error(
                "A esquerda da atribuicao precisa ser uma variavel");
        }

        IdentifierNode *id =
            static_cast<IdentifierNode *>(node->esquerda);

        Value valor =
            visitar(node->direita);

        escopoAtual->atribuir(
            id->nome,
            valor);

        return valor;
    }

    // =============================
    // AVALIA OS DOIS LADOS
    // =============================

    Value esquerda =
        visitar(node->esquerda);

    Value direita =
        visitar(node->direita);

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
        case ValueType::BYTES:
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
        case ValueType::BYTES:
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
    if (node->operador == "&&")
    {
        return Value::fromBoolean(
            esquerda.verdadeiro() &&
            direita.verdadeiro());
    }

    if (node->operador == "||")
    {
        return Value::fromBoolean(
            esquerda.verdadeiro() ||
            direita.verdadeiro());
    }

    throw std::runtime_error(
        "Operador invalido: " +
        node->operador);
}
Value Interpreter::visitarNumber(NumberNode *node)
{
    return Value::fromNumber(node->valor);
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

    if (objeto.tipo != ValueType::LISTA)
    {
        throw std::runtime_error(
            "Somente listas podem ser indexadas.");
    }

    int posicao =
        static_cast<int>(indice.numero);

    posicao--; // JLScript começa em 1

    if (posicao < 0 ||
        static_cast<size_t>(posicao) >= objeto.lista->valores.size())
    {
        throw std::runtime_error(
            "Indice fora da lista.");
    }

    return objeto.lista->valores[posicao];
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


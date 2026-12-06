#include "runtime/interpreter/interpreter.hpp"

#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/function.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_schema.hpp"

#include <stdexcept>
#include <unordered_set>

namespace
{
std::string styleRootName(const ASTNode *node)
{
    if (!node) return {};
    if (node->tipo == NodeType::IDENTIFIER)
        return static_cast<const IdentifierNode *>(node)->nome;
    if (node->tipo == NodeType::MEMBER)
        return styleRootName(static_cast<const MemberNode *>(node)->objeto);
    if (node->tipo == NodeType::METHOD_CALL)
        return styleRootName(static_cast<const MethodCallNode *>(node)->objeto);
    return {};
}

bool pureBuiltin(const std::string &name)
{
    static const std::unordered_set<std::string> names = {
        "str", "string", "int", "float", "bool", "len", "abs", "min", "max",
        "round", "floor", "ceil", "sqrt", "raiz", "pow", "potencia"};
    return names.count(name) != 0;
}

bool pureValueMethod(const std::string &name)
{
    static const std::unordered_set<std::string> names = {
        "toString", "paraTexto", "trim", "upper", "lower", "toUpperCase", "toLowerCase",
        "contains", "startsWith", "endsWith", "indexOf", "slice", "substring", "replace",
        "split", "join", "at", "charAt", "toInt", "toFloat", "toNumber", "format"};
    return names.count(name) != 0;
}

}

void Interpreter::validarExpressaoStyle(ASTNode *node,
                                        std::unordered_set<const FunctionNode *> &visitedFunctions)
{
    if (!node) return;
    const auto validateFunction = [&](const FunctionNode *function)
    {
        if (!function || !visitedFunctions.insert(function).second) return;
        validarExpressaoStyle(function->corpo, visitedFunctions);
    };
    switch (node->tipo)
    {
    case NodeType::NUMBER:
    case NodeType::DURATION:
    case NodeType::STYLE_LENGTH:
    case NodeType::COLOR:
    case NodeType::STRING:
    case NodeType::BOOLEAN:
    case NodeType::NULL_NODE:
    case NodeType::IDENTIFIER:
        return;
    case NodeType::LIST:
        for (auto *entry : static_cast<ListNode *>(node)->elementos)
            validarExpressaoStyle(entry, visitedFunctions);
        return;
    case NodeType::OBJECT:
        for (const auto &property : static_cast<ObjectNode *>(node)->propriedades)
            validarExpressaoStyle(property.second, visitedFunctions);
        return;
    case NodeType::MEMBER:
        validarExpressaoStyle(static_cast<MemberNode *>(node)->objeto, visitedFunctions);
        return;
    case NodeType::INDEX:
    {
        auto *index = static_cast<IndexNode *>(node);
        validarExpressaoStyle(index->objeto, visitedFunctions);
        validarExpressaoStyle(index->indice, visitedFunctions);
        return;
    }
    case NodeType::BINARY:
    {
        auto *binary = static_cast<BinaryNode *>(node);
        if (binary->operador == "=" || binary->operador == "+=" || binary->operador == "-=" ||
            binary->operador == "*=" || binary->operador == "/=" || binary->operador == "%=")
            throw std::runtime_error("StyleSideEffectError: atribuições não são permitidas ao calcular apresentação.");
        validarExpressaoStyle(binary->esquerda, visitedFunctions);
        validarExpressaoStyle(binary->direita, visitedFunctions);
        return;
    }
    case NodeType::UNARY:
    {
        auto *unary = static_cast<UnaryNode *>(node);
        if (unary->operador == "++" || unary->operador == "--")
            throw std::runtime_error("StyleSideEffectError: incremento/decremento não são permitidos ao calcular apresentação.");
        validarExpressaoStyle(unary->expressao, visitedFunctions);
        return;
    }
    case NodeType::CALL:
    {
        auto *call = static_cast<CallNode *>(node);
        for (auto *argument : call->argumentos) validarExpressaoStyle(argument, visitedFunctions);
        for (auto *argument : call->argumentosNomeados) validarExpressaoStyle(argument->valor, visitedFunctions);
        if (escopoAtual && escopoAtual->existeFuncao(call->nome))
        {
            validateFunction(escopoAtual->obterFuncao(call->nome));
            return;
        }
        if (!pureBuiltin(call->nome))
            throw std::runtime_error("StyleSideEffectError: chamada '" + call->nome + "()' não foi identificada como função pura.");
        return;
    }
    case NodeType::METHOD_CALL:
    {
        auto *call = static_cast<MethodCallNode *>(node);
        validarExpressaoStyle(call->objeto, visitedFunctions);
        for (auto *argument : call->argumentos) validarExpressaoStyle(argument, visitedFunctions);
        for (auto *argument : call->argumentosNomeados) validarExpressaoStyle(argument->valor, visitedFunctions);
        const auto root = styleRootName(call->objeto);
        if (escopoAtual && !root.empty() && escopoAtual->existe(root))
        {
            const auto receiver = escopoAtual->obter(root);
            if (receiver.tipo == ValueType::MODULE && receiver.modulo &&
                (receiver.modulo->getNome() == "calc" || receiver.modulo->getNome() == "math" || receiver.modulo->getNome() == "matematica"))
                return;
            if (receiver.tipo == ValueType::NATIVE_OBJECT && receiver.nativo && receiver.nativo->tipo() == "style" &&
                (call->metodo == "tem" || call->metodo == "has" || call->metodo == "obter" || call->metodo == "get" ||
                 call->metodo == "objeto" || call->metodo == "toObject"))
                return;
            if (receiver.tipo == ValueType::MODULE || receiver.tipo == ValueType::NATIVE_OBJECT || receiver.tipo == ValueType::OBJECT)
                throw std::runtime_error("StyleSideEffectError: método '" + call->metodo + "()' pode alterar estado ou acessar recursos externos.");
        }
        if (!pureValueMethod(call->metodo))
            throw std::runtime_error("StyleSideEffectError: método '" + call->metodo + "()' não foi identificado como função pura.");
        return;
    }
    case NodeType::FUNCTION_EXPRESSION:
    {
        auto *function = static_cast<FunctionExpressionNode *>(node);
        validarExpressaoStyle(function->corpo, visitedFunctions);
        return;
    }
    case NodeType::VARIABLE:
        validarExpressaoStyle(static_cast<VariableNode *>(node)->valor, visitedFunctions);
        return;
    case NodeType::RETURN:
        validarExpressaoStyle(static_cast<ReturnNode *>(node)->valor, visitedFunctions);
        return;
    case NodeType::BLOCK:
        for (auto *statement : static_cast<BlockNode *>(node)->comandos)
            validarExpressaoStyle(statement, visitedFunctions);
        return;
    case NodeType::IF:
    {
        auto *conditional = static_cast<IfNode *>(node);
        validarExpressaoStyle(conditional->condicao, visitedFunctions);
        validarExpressaoStyle(conditional->verdadeiro, visitedFunctions);
        validarExpressaoStyle(conditional->falso, visitedFunctions);
        return;
    }
    case NodeType::FUNCTION:
        validateFunction(static_cast<FunctionNode *>(node));
        return;
    default:
        throw std::runtime_error("StyleSideEffectError: esta operação não é permitida ao calcular apresentação.");
    }
}

Value Interpreter::visitarStyleBlock(StyleBlockNode *node)
{
    const bool ownsCollector = styleValueCollector == nullptr;
    std::shared_ptr<Object> properties;
    Scope localScope(escopoAtual);
    Scope *previousScope = escopoAtual;
    Object *previousCollector = styleValueCollector;
    if (ownsCollector)
    {
        properties = std::make_shared<Object>();
        styleValueCollector = properties.get();
        escopoAtual = &localScope;
    }
    ++styleEvaluationDepth;
    struct Restore
    {
        Interpreter &interpreter;
        Scope *scope;
        Object *collector;
        ~Restore()
        {
            --interpreter.styleEvaluationDepth;
            interpreter.escopoAtual = scope;
            interpreter.styleValueCollector = collector;
        }
    } restore{*this, previousScope, previousCollector};

    for (auto *statement : node->statements)
    {
        if (statement->tipo != NodeType::STYLE_PROPERTY && statement->tipo != NodeType::IF &&
            statement->tipo != NodeType::VARIABLE && statement->tipo != NodeType::FUNCTION &&
            statement->tipo != NodeType::STYLE_BLOCK)
            throw std::runtime_error("StyleContextError: style aceita propriedades, variáveis locais, funções auxiliares e se/senao.");
        if (statement->tipo == NodeType::VARIABLE)
        {
            std::unordered_set<const FunctionNode *> visited;
            validarExpressaoStyle(static_cast<VariableNode *>(statement)->valor, visited);
        }
        else if (statement->tipo == NodeType::IF)
        {
            std::unordered_set<const FunctionNode *> visited;
            validarExpressaoStyle(static_cast<IfNode *>(statement)->condicao, visited);
        }
        visitar(statement);
    }
    if (!ownsCollector) return Value::semRetorno();
    return Value::fromOwnedObject(std::move(properties));
}

Value Interpreter::visitarStyleProperty(StylePropertyNode *node)
{
    if (!styleValueCollector)
        throw std::runtime_error("StyleContextError: propriedade fora de um bloco style.");
    std::unordered_set<const FunctionNode *> visited;
    try
    {
        validarExpressaoStyle(node->value, visited);
        const Value value = visitar(node->value);
        if (node->name != "terminal" && node->name != "jlshell" && node->name != "ui" &&
            node->name != "hover" && node->name != "focus" && node->name != "foco" &&
            node->name != "active" && node->name != "ativo" && node->name != "efeito" &&
            node->name != "effect" && node->name != "duracao" && node->name != "duration" &&
            node->name != "delay" && node->name != "repetir" && node->name != "repeat")
        {
            const auto property = StyleSchema::resolve(node->name);
            StyleSchema::validate(property, value);
        }
        styleValueCollector->definir(node->name, value);
        return Value::semRetorno();
    }
    catch (const std::exception &error)
    {
        throw std::runtime_error("Linha " + std::to_string(node->line) + ", coluna " + std::to_string(node->column) +
                                 ", propriedade '" + node->name + "': " + error.what());
    }
}

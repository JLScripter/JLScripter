#include "runtime/interpreter/interpreter.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/error_value.hpp"
#include <exception>

static bool compararValores(const Value &a, const Value &b)
{
    if (a.tipo != b.tipo)
        return false;

    switch (a.tipo)
    {
    case ValueType::NUMBER:
        return a.numero == b.numero;

    case ValueType::DURATION:
        return a.duracaoMs == b.duracaoMs;

    case ValueType::COLOR:
        return a.cor == b.cor;

    case ValueType::STRING:
        return a.texto == b.texto;
    case ValueType::BYTES:
        return a == b;

    case ValueType::BOOLEAN:
        return a.booleano == b.booleano;

    case ValueType::NULL_VALUE:
        return true;

    default:
        return a.toString() == b.toString();
    }
}

Value Interpreter::visitarTry(TryNode *node)
{
    std::exception_ptr pending;
    try
    {
        try { visitar(node->body); }
        catch (const ReturnException &) { throw; } // controle de fluxo nao e erro capturavel
        catch (const std::exception &error)
        {
            if (!node->handler) throw;
            const auto *structured = dynamic_cast<const JLRuntimeError *>(&error);
            const auto diagnostic = structured ? JLError::analisar(*structured, "") : JLError::analisar(error.what(), "");
            auto object = std::make_shared<Object>();
            auto field = [object](const char *english, const char *portuguese, const std::string &text)
            {
                const Value value = Value::fromString(text);
                object->definir(english, value);
                object->definir(portuguese, value);
            };
            field("code", "codigo", JLError::identificador(diagnostic.code));
            field("message", "mensagem", error.what());
            field("category", "categoria", structured ? structured->category : "legacy");
            field("function", "funcao", diagnostic.funcao);
            field("parameter", "parametro", diagnostic.parametro);
            field("expected", "esperado", diagnostic.esperado);
            field("received", "recebido", diagnostic.recebido);
            field("value", "valor", diagnostic.valor);
            field("hint", "dica", diagnostic.sugestao);
            field("cause", "causa", diagnostic.causa);
            field("file", "arquivo", diagnostic.arquivo);
            object->definir("line", Value::fromNumber(diagnostic.linha));
            object->definir("linha", Value::fromNumber(diagnostic.linha));
            object->definir("column", Value::fromNumber(diagnostic.coluna));
            object->definir("coluna", Value::fromNumber(diagnostic.coluna));
            Scope captured(escopoAtual);
            Scope *previous = escopoAtual;
            escopoAtual = &captured;
            try
            {
                const auto *thrown=dynamic_cast<const ValueError*>(&error);
                captured.definir(node->errorName, thrown?thrown->detail:Value::fromOwnedObject(object));
                visitar(node->handler);
            }
            catch (...) { escopoAtual = previous; throw; }
            escopoAtual = previous;
        }
    }
    catch (...) { pending = std::current_exception(); }
    // Finalmente executa tambem em return/break/continue. Seu erro/retorno
    // substitui o anterior, como nas demais linguagens com finally.
    if (node->finalizer) visitar(node->finalizer);
    if (pending) std::rethrow_exception(pending);
    return Value::semRetorno();
}

Value Interpreter::visitarBlock(
    BlockNode *node)
{

    Value resultado =
        Value::null();

    for (ASTNode *comando : node->comandos)
    {
        resultado =
            visitar(comando);
    }

    return resultado;
}

Value Interpreter::visitarIf(
    IfNode *node)
{

    Value condicao =
        visitar(node->condicao);

    if (condicao.verdadeiro())
    {

        if (node->verdadeiro != nullptr)
        {
            return visitar(
                node->verdadeiro);
        }
    }
    else
    {

        if (node->falso != nullptr)
        {
            return visitar(
                node->falso);
        }
    }

    return Value::null();
}

Value Interpreter::visitarWhile(
    WhileNode *node)
{

    while (!TimeRuntime::paradaFoiSolicitada() &&
           visitar(node->condicao).verdadeiro())
    {
        try
        {
            visitar(node->corpo);
        }
        catch (BreakException &)
        {
            break;
        }
        catch (ContinueException &)
        {
            // Volta para a condicao (reavaliada no topo do while).
        }
    }

    return Value::null();
}

Value Interpreter::visitarFor(
    ForNode *node)
{

    if (node->inicializador)
    {
        visitar(node->inicializador);
    }

    while (!TimeRuntime::paradaFoiSolicitada() &&
           (!node->condicao || visitar(node->condicao).verdadeiro()))
    {

        try
        {
            visitar(node->corpo);
        }
        catch (BreakException &)
        {
            break;
        }
        catch (ContinueException &)
        {
            // Pula o restante do corpo e segue para o incremento.
        }

        if (node->incremento)
        {
            visitar(node->incremento);
        }
    }

    return Value::null();
}

Value Interpreter::visitarSwitch(SwitchNode *node)
{
    Value valorSwitch = visitar(node->expressao);
    CaseNode *fallback = nullptr, *selected = nullptr;
    for (CaseNode *caso : node->casos)
    {
        // default
        if (caso->padrao)
        {
            fallback = caso;
            continue;
        }

        // compara todos os valores do case
        for (ASTNode *expr : caso->valores)
        {
            Value valorCase = visitar(expr);

            if (compararValores(valorSwitch, valorCase))
            {
                selected = caso;
                break;
            }
        }
        if (selected) break;
    }
    if (!selected) selected = fallback;
    if (selected)
    {
        try { return visitar(selected->corpo); }
        catch (const BreakException &) { /* break belongs to this selection. */ }
    }
    return Value::null();
}

Value Interpreter::visitarReturn(
    ReturnNode *node)
{

    if (node->valor == nullptr)
    {
        throw ReturnException(
            Value::null());
    }

    throw ReturnException(
        visitar(
            node->valor));
}
// VISITACALL

Value Interpreter::visitarBreak(BreakNode *)
{
    throw BreakException();
}

Value Interpreter::visitarContinue(ContinueNode *)
{
    throw ContinueException();
}

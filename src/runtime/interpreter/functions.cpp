#include "runtime/interpreter/interpreter.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

Value Interpreter::visitarFunction(FunctionNode *node)
{
    // As formas `nome() {}` e `func nome() {}` chegam ao mesmo FunctionNode.
    // Mantemos o índice histórico de declarações para compatibilidade e também
    // expomos a função como Value, permitindo armazenar, passar e retornar a
    // mesma representação usada por funções anônimas.
    escopoAtual->definirFuncao(
        node->nome,
        node);

    if (escopoAtual == &global)
    {
        escopoAtual->definir(node->nome, Value::fromFunction(new Function(
                                             node->nome, node->parametros, node->corpo, &global,
                                             node->valoresPadrao)));
    }
    else
    {
        escopoAtual->definir(node->nome, Value::fromFunction(new Function(
                                             node->nome, node->parametros, node->corpo,
                                             Scope::capturar(escopoAtual, &global), node->valoresPadrao)));
    }

    return Value::null();
}

CallArguments Interpreter::avaliarArgumentos(
    const std::vector<ASTNode *> &posicionais,
    const std::vector<NamedArgumentNode *> &nomeados)
{
    CallArguments resultado;
    for (ASTNode *argumento : posicionais)
        resultado.positional.push_back(visitar(argumento));
    for (NamedArgumentNode *argumento : nomeados)
        resultado.named.emplace(argumento->nome, visitar(argumento->valor));
    return resultado;
}

Value Interpreter::executarFunctionValue(Function *funcao, const std::vector<Value> &argumentos)
{
    return executarFunctionValue(funcao, CallArguments{argumentos, {}});
}

std::function<Value(const std::vector<Value> &)> Interpreter::criarCallbackIsolado(Function *funcao)
{
    if (!funcao)
        throw std::runtime_error("Callback isolado inválido.");
    const std::string nome = funcao->getNome();
    const std::vector<std::string> parametros = funcao->getParametros();
    const std::vector<ASTNode *> padroes = funcao->getValoresPadrao();
    ASTNode *corpo = funcao->getCorpo();
    return [nome, parametros, padroes, corpo](const std::vector<Value> &argumentos)
    {
        Interpreter isolado;
        Function callback(nome, parametros, corpo, &isolado.global, padroes);
        return isolado.executarFunctionValue(&callback, argumentos);
    };
}

Value Interpreter::executarFunctionValue(Function *funcao, const CallArguments &argumentos)
{
    Scope novoEscopo(funcao->getClosure());
    Scope *anterior = escopoAtual;
    escopoAtual = &novoEscopo;
    const auto &parametros = funcao->getParametros();
    const auto &padroes = funcao->getValoresPadrao();

    Value resultado;
    try
    {
        if (argumentos.positional.size() > parametros.size())
            throw std::runtime_error("ArgumentError: a função '" + funcao->getNome() +
                                     "' recebeu argumentos posicionais demais.");

        std::vector<bool> informado(parametros.size(), false);
        std::vector<Value> valores(parametros.size());
        for (size_t i = 0; i < argumentos.positional.size(); ++i)
        {
            valores[i] = argumentos.positional[i];
            informado[i] = true;
        }
        for (const auto &nomeado : argumentos.named)
        {
            const auto encontrado = std::find(parametros.begin(), parametros.end(), nomeado.first);
            if (encontrado == parametros.end())
                throw std::runtime_error("ArgumentError: o argumento '" + nomeado.first +
                                         "' não existe em '" + funcao->getNome() + "'.");
            const size_t indice = static_cast<size_t>(std::distance(parametros.begin(), encontrado));
            if (informado[indice])
                throw std::runtime_error("ArgumentError: o argumento '" + nomeado.first +
                                         "' foi informado como posicional e também por nome.");
            valores[indice] = nomeado.second;
            informado[indice] = true;
        }
        for (size_t i = 0; i < parametros.size(); ++i)
        {
            if (!informado[i])
            {
                if (i >= padroes.size() || !padroes[i])
                    throw std::runtime_error("ArgumentError: o argumento obrigatório '" + parametros[i] +
                                             "' não foi informado em '" + funcao->getNome() + "'.");
                valores[i] = visitar(padroes[i]);
            }
            escopoAtual->definir(parametros[i], valores[i]);
        }
        visitar(funcao->getCorpo());
        resultado = Value::semRetorno();
    }
    catch (ReturnException &retorno)
    {
        resultado = retorno.valor;
    }
    catch (const JLRuntimeError &)
    {
        escopoAtual = anterior;
        throw;
    }
    catch (const std::exception &error)
    {
        escopoAtual = anterior;
        throw std::runtime_error(std::string(error.what()) + "\n  em " + funcao->getNome() + "()");
    }
    catch (...)
    {
        escopoAtual = anterior;
        throw;
    }

    escopoAtual = anterior;
    return resultado;
}

Value Interpreter::visitarFunctionExpression(FunctionExpressionNode *node)
{
    if (escopoAtual == &global)
        return Value::fromFunction(new Function(
            "<anonima>", node->parametros, node->corpo, &global, node->valoresPadrao));

    // Captura todo o ambiente léxico no momento da criação. O shared_ptr fica
    // pertencendo ao Function e sobrevive ao retorno do escopo da pilha.
    return Value::fromFunction(new Function(
        "<anonima>", node->parametros, node->corpo,
        Scope::capturar(escopoAtual, &global), node->valoresPadrao));
}

Value Interpreter::visitarCall(CallNode *node)
{
    CallArguments argumentos = avaliarArgumentos(node->argumentos, node->argumentosNomeados);

    if (node->nome == "rgb" || node->nome == "rgba")
    {
        const size_t expected = node->nome == "rgb" ? 3 : 4;
        if (argumentos.hasNamed() || argumentos.positional.size() != expected)
            throw std::runtime_error("StyleColorError: " + node->nome + "() exige " + std::to_string(expected) + " números.");
        int channels[4] = {0, 0, 0, 255};
        for (size_t i = 0; i < 3; ++i)
        {
            const Value &part = argumentos.positional[i];
            if (part.tipo != ValueType::NUMBER || part.numero < 0 || part.numero > 255 || part.numero != std::floor(part.numero))
                throw std::runtime_error("StyleColorError: canais RGB devem ser inteiros entre 0 e 255.");
            channels[i] = static_cast<int>(part.numero);
        }
        if (expected == 4)
        {
            const Value &alpha = argumentos.positional[3];
            if (alpha.tipo != ValueType::NUMBER || alpha.numero < 0 || alpha.numero > 1)
                throw std::runtime_error("StyleColorError: alpha deve estar entre 0 e 1.");
            channels[3] = static_cast<int>(std::lround(alpha.numero * 255));
        }
        const char *digits = "0123456789abcdef";
        std::string result = "#";
        for (size_t i = 0; i < expected; ++i)
        {
            result += digits[(channels[i] >> 4) & 15];
            result += digits[channels[i] & 15];
        }
        return Value::fromString(result);
    }

    if (node->nome == "esperar" || node->nome == "wait")
    {
        if (argumentos.hasNamed() || argumentos.positional.size() != 1)
            throw std::runtime_error(node->nome + "() espera exatamente uma duração.");
        tempoRuntime.esperar(TimeRuntime::extrairDuracao(argumentos.positional[0], node->nome + "()"));
        return Value::null();
    }

    // Função nativa
    if (Builtin::existe(node->nome))
    {
        return Builtin::executar(
            node->nome,
            argumentos);
    }

    // Funções são valores de primeira classe: `va f = func() {}; f();`.
    // Uma variável existente que não contém função recebe um erro específico,
    // em vez de cair no diagnóstico genérico de função inexistente.
    if (escopoAtual->existe(node->nome))
    {
        Value chamada = escopoAtual->obter(node->nome);
        if (chamada.tipo == ValueType::MODULE && chamada.modulo && chamada.modulo->existeNativo("__call"))
            return chamada.modulo->executarNativo("__call", argumentos);
        if (chamada.tipo != ValueType::FUNCTION || !chamada.funcao)
            throw std::runtime_error("O valor '" + node->nome + "' não pode ser chamado porque não é uma função.");
        return executarFunctionValue(chamada.funcao, argumentos);
    }

    // Função do usuário
    if (escopoAtual->existeFuncao(node->nome))
    {
        FunctionNode *func =
            escopoAtual->obterFuncao(node->nome);

        Function temporaria(func->nome, func->parametros, func->corpo, escopoAtual, func->valoresPadrao);
        return executarFunctionValue(&temporaria, argumentos);
    }

    throw std::runtime_error(
        "Funcao nao encontrada: " +
        node->nome);
}


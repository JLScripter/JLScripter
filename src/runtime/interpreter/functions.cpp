#include "runtime/interpreter/interpreter.hpp"
#include "std/thread/thread_transfer.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include "runtime/math/native_math.hpp"
#include "runtime/core/error_value.hpp"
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

    escopoAtual->obter(node->nome).funcao->setAsync(node->asynchronous);
    return Value::null();
}

CallArguments Interpreter::avaliarArgumentos(
    const std::vector<ASTNode *> &posicionais,
    const std::vector<NamedArgumentNode *> &nomeados, std::size_t maxTextArgumentBytes)
{
    CallArguments resultado;
    std::size_t textBytes=0;
    const auto evaluate = [&](ASTNode* node) {
        auto value=visitar(node);
        if(maxTextArgumentBytes && value.tipo==ValueType::STRING)
        {
            if(value.texto.size()>maxTextArgumentBytes-textBytes)
                throw JLRuntimeError(JLErrorCode::ARGUMENT,"StringSizeError: argumentos de texto excedem o limite agregado de 16 MiB.","string");
            textBytes+=value.texto.size();
        }
        return value;
    };
    for (ASTNode *argumento : posicionais)
        resultado.positional.push_back(evaluate(argumento));
    for (NamedArgumentNode *argumento : nomeados)
        resultado.named.emplace(argumento->nome, evaluate(argumento->valor));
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
    const bool restricted = restrictedExecution;
    const bool asynchronous = funcao->isAsync();
    return [nome, parametros, padroes, corpo, restricted, asynchronous](const std::vector<Value> &argumentos)
    {
        Interpreter isolado(restricted);
        Function callback(nome, parametros, corpo, &isolado.global, padroes);
        callback.setAsync(asynchronous);
        auto result = isolado.executarFunctionValue(&callback, argumentos);
        isolado.aguardarAsync();
        if (auto pending = result.tipo == ValueType::NATIVE_OBJECT ? std::dynamic_pointer_cast<AsyncValue>(result.nativo) : nullptr)
            return jls::threads::transferResult(pending->context()->await(pending));
        return jls::threads::transferResult(result);
    };
}

Value Interpreter::executarFunctionValue(Function *funcao, const CallArguments &argumentos)
{
    if(!funcao->isAsync())return executarFunctionBody(funcao,argumentos,false);
    auto future=asyncContext->create();auto retained=funcao->capturarClosure(&global);
    asyncContext->post([this,future,retained,argumentos]{
        if(!future->pending())return;
        try {future->resolve(executarFunctionBody(retained.get(),argumentos,true));}
        catch(const ValueError &e){future->reject(e.detail);}
        catch(const JLRuntimeError &e){ErrorInfo info;info.type="RuntimeError";info.message=e.what();info.code=e.code;future->reject(errorValue(info));}
        catch(const std::exception &e){future->reject(errorValue("RuntimeError",e.what()));}
    });return Value::fromNative(future);
}
Value Interpreter::executarFunctionBody(Function *funcao, const CallArguments &argumentos, bool allowAwait)
{
    // Bound language recursion before it exhausts the native Windows stack.
    // Count every synchronous entry, including callbacks and default expressions.
    if (functionCallDepth >= 128)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
            "RecursionLimitError: chamadas de funcao excedem o limite seguro de 128 niveis.", funcao->getNome());
    struct CallDepthGuard
    {
        std::size_t &depth;
        explicit CallDepthGuard(std::size_t &value) : depth(value) { ++depth; }
        ~CallDepthGuard() { --depth; }
    } callDepthGuard(functionCallDepth);
    struct Restore {bool &target;bool previous;~Restore(){target=previous;}} restore{awaitAllowed,awaitAllowed};
    awaitAllowed=allowAwait;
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
    std::shared_ptr<Function> function;
    if(escopoAtual==&global)function=std::make_shared<Function>("<anonima>",node->parametros,node->corpo,&global,node->valoresPadrao);
    else function=std::make_shared<Function>("<anonima>",node->parametros,node->corpo,Scope::capturar(escopoAtual,&global),node->valoresPadrao);
    function->setAsync(node->asynchronous);
    return Value::fromOwnedFunction(std::move(function));
}

Value Interpreter::callbackColecao(const Value &function, const std::vector<Value> &provided)
{
    if (function.tipo != ValueType::FUNCTION || !function.funcao)
        throw JLRuntimeError(JLErrorCode::TYPE,"CallbackError: era esperada uma função JLScript.","collections.callback");
    auto args = provided;
    args.resize(std::min(args.size(), function.funcao->getParametros().size()));
    return executarFunctionValue(function.funcao,args);
}

Value Interpreter::visitarCall(CallNode *node)
{
    return chamarNome(node->nome, avaliarArgumentos(node->argumentos, node->argumentosNomeados));
}

Value Interpreter::chamarNome(const std::string &name, const CallArguments &argumentos)
{

    // A mesma resolução léxica usada para ler identificadores deve decidir a
    // chamada: uma função do usuário não pode ser trocada por um builtin homônimo.
    if (escopoAtual->existe(name))
    {
        Value chamada = escopoAtual->obter(name);
        if (chamada.tipo == ValueType::MODULE && chamada.modulo && chamada.modulo->existeNativo("__call"))
            return chamada.modulo->executarNativo("__call", argumentos);
        if (chamada.tipo != ValueType::FUNCTION || !chamada.funcao)
            throw std::runtime_error("O valor '" + name + "' não pode ser chamado porque não é uma função.");
        return executarFunctionValue(chamada.funcao, argumentos);
    }
    if (escopoAtual->existeFuncao(name))
    {
        FunctionNode *func = escopoAtual->obterFuncao(name);
        Function temporaria(func->nome, func->parametros, func->corpo, escopoAtual, func->valoresPadrao);
        return executarFunctionValue(&temporaria, argumentos);
    }

    if (name == "rgb" || name == "rgba")
    {
        const size_t expected = name == "rgb" ? 3 : 4;
        if (argumentos.hasNamed() || argumentos.positional.size() != expected)
            throw std::runtime_error("StyleColorError: " + name + "() exige " + std::to_string(expected) + " números.");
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

    if (name == "esperar" || name == "wait")
    {
        if (argumentos.hasNamed() || argumentos.positional.size() != 1)
            throw std::runtime_error(name + "() espera exatamente uma duração.");
        tempoRuntime.esperar(TimeRuntime::extrairDuracao(argumentos.positional[0], name + "()"));
        return Value::null();
    }

    // Função nativa
    if (Builtin::existe(name))
    {
        if (restrictedExecution && !NativeMath::existe(name) && name != "mostrar" && name != "show" &&
            name != "str" && name != "int" && name != "float" &&
            name != "chat" && name != "ler" && name != "senha")
            throw std::runtime_error("Execucao restrita da IA: funcao nativa bloqueada: " + name);
        return Builtin::executar(
            name,
            argumentos);
    }

    throw std::runtime_error(
        "Funcao nao encontrada: " +
        name);
}

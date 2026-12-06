#include "runtime/interpreter/interpreter.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/core/module.hpp"
#include "std/audio/wav_audio.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/collections/collection_methods.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <map>

namespace {
    // Only name adaptation; string algorithms remain in NativeText.
    const std::map < std::string,
    std::string > adapterAliases = {
        {
            "limparEspacos",
            "aparar"
        }
    };
    [[noreturn]] void invalidStage(const std::string & name) {
        throw JLRuntimeError(JLErrorCode::FLOW_STAGE,
            "PipelineCallError: a etapa '" + name + "' não é uma função síncrona.", name);
    }
    void synchronous(const Value & value) {
        if (value.tipo == ValueType::NATIVE_OBJECT && std::dynamic_pointer_cast < AsyncValue >(value.nativo))
        throw JLRuntimeError(JLErrorCode::FLOW_TYPE,
            "PipelineAsyncError: Flow V1 não encadeia valores assíncronos. Use aguarda/await antes do pipeline.", "pipeline");
    }
}
Value Interpreter::aplicarEtapa(ASTNode * target, const Value & input) {
    std::string name;
    ASTNode * receiverNode = nullptr;
    const std::vector < ASTNode * > * positional = nullptr;
    const std::vector < NamedArgumentNode * > * named = nullptr;
    if (target->tipo == NodeType::IDENTIFIER) name = static_cast < IdentifierNode * >(target)->nome;
    else if (target->tipo == NodeType::CALL) {
        auto * call = static_cast < CallNode * >(target);
        name = call->nome;
        positional = & call->argumentos;
        named = & call->argumentosNomeados;
    } else if (target->tipo == NodeType::MEMBER) {
        auto * member = static_cast < MemberNode * >(target);
        receiverNode = member->objeto;
        name = member->nome;
    } else if (target->tipo == NodeType::METHOD_CALL) {
        auto * call = static_cast < MethodCallNode * >(target);
        receiverNode = call->objeto;
        name = call->metodo;
        positional = & call->argumentos;
        named = & call->argumentosNomeados;
    }
    // Evaluate the qualified receiver before explicit arguments, exactly once.
    Value receiver;
    if (receiverNode) receiver = visitar(receiverNode);
    CallArguments arguments;
    if (positional) arguments = avaliarArgumentos(* positional, * named);
    arguments.positional.insert(arguments.positional.begin(), input);
    const auto invoke = [&](const Value & function) {
        if (function.tipo != ValueType::FUNCTION ||!function.funcao || function.funcao->isAsync()) invalidStage(name);
        return executarFunctionValue(function.funcao, arguments);
    };
    const auto collectionCallback = [this](const Value & fn, const std::vector<Value> & provided) {
        if (fn.tipo == ValueType::FUNCTION && fn.funcao && fn.funcao->isAsync()) invalidStage("callback");
        return callbackColecao(fn, provided);
    };
    if (receiverNode) {
        if (receiver.tipo == ValueType::MODULE && receiver.modulo)
        return receiver.modulo->executarNativo(name, arguments);
        if (receiver.tipo == ValueType::NATIVE_OBJECT && receiver.nativo && receiver.nativo->possuiMetodo(name))
        return receiver.nativo->executarMetodoNomeado(name, arguments);
        if (receiver.tipo == ValueType::OBJECT && receiver.objeto && receiver.objeto->existe(name)) return invoke(receiver.objeto->obter(name));
        if (const auto *method = Collections::find(receiver.tipo, name)) {
            if (arguments.hasNamed()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
                "PipelineArgumentError: adaptadores de coleções usam argumentos posicionais.", name);
            const auto result = Collections::call(receiver, name, arguments.positional, collectionCallback);
            return method->mutates ? receiver : result;
        }
        throw JLRuntimeError(JLErrorCode::FLOW_STAGE,
            "PipelineFunctionError: função qualificada não encontrada: " + name, name);
    }
    if (name.empty()) return invoke(visitar(target));
    // Lexical functions and native Core functions win over collection adapters.
    if (escopoAtual->existe(name) || escopoAtual->existeFuncao(name)) {
        if (escopoAtual->existe(name)) {
            const auto binding = escopoAtual->obter(name);
            if (binding.tipo != ValueType::FUNCTION ||!binding.funcao || binding.funcao->isAsync()) invalidStage(name);
        }
        return chamarNome(name, arguments);
    }
    if (input.tipo == ValueType::NATIVE_OBJECT && input.nativo && input.nativo->possuiMetodo(name)) {
        const bool musical = input.nativo->tipo()=="audio.wav" && WavAudio::musicalStage(name);
        if (musical && !escopoAtual->containsModule(moduleRegistry.resolver("fl")))
            throw JLRuntimeError(JLErrorCode::INVALID_IMPORT,"JLS-AUDIO-002: importe [#fl, #audio] para usar o processamento musical em pipeline.",name);
        arguments.positional.erase(arguments.positional.begin());
        const auto result = input.nativo->executarMetodoNomeado(name, arguments);
        return musical ? input : result;
    }
    if (Builtin::existe(name)) return chamarNome(name, arguments);
    const auto alias = adapterAliases.find(name);
    const auto methodName = alias == adapterAliases.end()?name: alias->second;
    const auto * method = Collections::find(input.tipo, methodName);
    if (!method) {
        for (const auto & known: Collections::methods())
        if (methodName == known.name || methodName == known.alias)
        throw JLRuntimeError(JLErrorCode::FLOW_TYPE,
            "PipelineTypeError: " + name + "() não aceita entrada " + NativeValidation::typeName(input.tipo) + ".", name, "entrada", "tipo compatível", NativeValidation::typeName(input.tipo));
        throw JLRuntimeError(JLErrorCode::FUNCTION_NOT_FOUND,
            "PipelineFunctionError: função não encontrada: " + name, name);
    }
    if (arguments.hasNamed()) throw JLRuntimeError(JLErrorCode::ARGUMENT,
        "PipelineArgumentError: adaptadores de coleções usam argumentos posicionais.", name);
    arguments.positional.erase(arguments.positional.begin());
    const auto result = Collections::call(input, methodName, arguments.positional, collectionCallback);
    // Keep ordinary method return contracts; only the pipeline adapter forwards
    // the same mutable instance. Transformations return their normal new value.
    return method->mutates?input: result;
}
Value Interpreter::visitarPipeline(PipelineNode * node) {
    Value value = visitar(node->input);
    for (std::size_t index = 0; index < node->stages.size(); ++index) {
        const auto & stage = node->stages[index];
        const auto enrich = [&](JLRuntimeError & error) {
            const auto detail = "Etapa: " + std::to_string(index + 1) + "; Entrada: " + NativeValidation::typeName(value.tipo);
            error.cause = detail +(error.cause.empty()?"": "; " + error.cause);
            if (error.sourceLine == 0) {
                error.sourceLine = stage.line;
                error.sourceColumn = stage.column;
                error.sourceIsData = false;
                if (!sourceStack.empty()) error.sourceFile = sourceStack.back().u8string();
            }
            if (error.hint.empty()) error.hint = "Confira o tipo da entrada e os parâmetros desta etapa; a cadeia parou antes da próxima função.";
        };
        try {
            synchronous(value);
            auto next = aplicarEtapa(stage.target, value);
            synchronous(next);
            value = std::move(next);
        } catch (JLRuntimeError & error) {
            enrich(error);
            throw;
        }
        catch (const std::exception & original) {
            const auto diagnostic = JLError::analisar(original.what(), "");
            JLRuntimeError error(diagnostic.code == JLErrorCode::INTERNAL?JLErrorCode::FLOW_STAGE: diagnostic.code,
                
                original.what(), "pipeline");
            enrich(error);
            throw error;
        }
    }
    return value;
}
Value Interpreter::visitarExtract(ExtractNode * node) {
    const auto source = visitar(node->source);
    const auto fail = [&](const std::string & message) {
        JLRuntimeError error(JLErrorCode::FLOW_EXTRACT, message, "extract");
        error.sourceLine = node->line;
        error.sourceColumn = node->column;
        error.sourceIsData = false;
        if (!sourceStack.empty()) error.sourceFile = sourceStack.back().u8string();
        error.hint = "Use nomes simples de campos existentes ou posições presentes na lista; nenhuma variável desta extração foi alterada.";
        throw error;
    };
    if (node->object &&(source.tipo != ValueType::OBJECT ||!source.objeto)) fail("ExtractTypeError: padrão { nomes } exige objeto.");
    if (!node->object &&(source.tipo != ValueType::LISTA ||!source.lista)) fail("ExtractTypeError: padrão [nomes] exige lista.");
    std::vector < std::pair < std::string,
    Value >> bindings;
    for (std::size_t i = 0; i < node->names.size(); ++i) {
        const auto & name = node->names[i];
        if (node->object) {
            if (!source.objeto->existe(name)) fail("ExtractPropertyError: propriedade obrigatória ausente: " + name);
            bindings.emplace_back(name, source.objeto->obter(name));
        } else {
            if (i >= source.lista->valores.size()) fail("ExtractIndexError: posição " + std::to_string(i) + " ausente na lista.");
            bindings.emplace_back(name, source.lista->valores[i]);
        }
    }
    escopoAtual->definirLote(bindings);
    return source;
}

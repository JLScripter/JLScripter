#include "std/compiler/compiler_module.hpp"

#include "tooling/language/language_kit.hpp"
#include "frontend/lexer/lexer.hpp"
#include "runtime/core/call_arguments.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/object.hpp"
#include "std/common/module_utils.hpp"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <stdexcept>

namespace
{
    std::string requireText(const Value &value, const std::string &field)
    {
        if (value.tipo != ValueType::STRING)
            throw std::runtime_error("ArgumentError: compiler exige texto em '" + field + "'.");
        return value.texto;
    }

    std::string objectText(Object *object, const std::string &field, const std::string &fallback = {})
    {
        if (!object || !object->existe(field))
            return fallback;
        return requireText(object->obter(field), field);
    }

    std::vector<std::string> stringList(const Value &value, const std::string &field)
    {
        if (value.tipo != ValueType::LISTA || !value.lista)
            throw std::runtime_error("ArgumentError: compiler exige lista em '" + field + "'.");
        std::vector<std::string> result;
        for (const Value &item : value.lista->valores)
            result.push_back(requireText(item, field));
        return result;
    }

    class LanguageObject final : public NativeObject
    {
    public:
        explicit LanguageObject(LanguageKit::Definition definition)
            : NativeObject("compiler.language"), definition(std::move(definition))
        {
            LanguageKit::applyDefaults(this->definition);
        }

        std::string representar() const override
        {
            return "[Language " + definition.name + " " + definition.version + "]";
        }

        bool possuiPropriedade(const std::string &name) const override
        {
            return name == "name" || name == "nome" || name == "status";
        }

        Value obterPropriedade(const std::string &name) const override
        {
            if (name == "name" || name == "nome")
                return Value::fromString(definition.name);
            if (name == "status")
                return Value::fromString(built ? "BUILT" : "CONFIGURING");
            return NativeObject::obterPropriedade(name);
        }

        bool possuiMetodo(const std::string &name) const override
        {
            static const std::vector<std::string> methods{
                "extension", "extensao", "version", "versao", "typing", "tipagem",
                "execution", "execucao", "feature", "recurso", "keyword", "palavraChave",
                "operator", "operador", "comments", "comentarios", "strings", "build", "construir",
                "featureStatus", "estadoRecurso"};
            return std::find(methods.begin(), methods.end(), name) != methods.end();
        }

        Value executarMetodoNomeado(const std::string &method, const CallArguments &args) override
        {
            if (method == "extension" || method == "extensao")
                return setText(args, definition.extension, method);
            if (method == "version" || method == "versao")
                return setText(args, definition.version, method);
            if (method == "typing" || method == "tipagem")
                return setText(args, definition.typing, method);
            if (method == "execution" || method == "execucao")
                return setText(args, definition.execution, method);
            if (method == "feature" || method == "recurso")
                return addFeature(args);
            if (method == "keyword" || method == "palavraChave")
                return addKeyword(args);
            if (method == "operator" || method == "operador")
                return addOperator(args);
            if (method == "comments" || method == "comentarios")
                return setComments(args);
            if (method == "strings")
                return setStrings(args);
            if (method == "featureStatus" || method == "estadoRecurso")
                return getFeatureStatus(args);
            if (method == "build" || method == "construir")
            {
                if (!args.positional.empty() || args.hasNamed())
                    throw std::runtime_error("ArgumentError: lang.build() não recebe argumentos.");
                const std::string path = LanguageKit::save(definition, std::filesystem::current_path()).string();
                built = true;
                return Value::fromString(path);
            }
            return NativeObject::executarMetodoNomeado(method, args);
        }

    private:
        LanguageKit::Definition definition;
        bool built = false;

        Value setText(const CallArguments &args, std::string &target, const std::string &method)
        {
            if (args.positional.size() != 1 || args.hasNamed())
                throw std::runtime_error("ArgumentError: lang." + method + "() espera um texto.");
            target = requireText(args.positional[0], method);
            return Value::fromBoolean(true);
        }

        Value addFeature(const CallArguments &args)
        {
            if (args.positional.empty() || args.positional.size() > 2 || args.hasNamed())
                throw std::runtime_error("ArgumentError: lang.feature(nome, opções?) recebeu argumentos inválidos.");
            const std::string feature = requireText(args.positional[0], "feature");
            definition.features.insert(feature);
            if (args.positional.size() == 2)
            {
                if (args.positional[1].tipo != ValueType::OBJECT || !args.positional[1].objeto)
                    throw std::runtime_error("ArgumentError: opções de feature devem ser objeto.");
                Object *options = args.positional[1].objeto;
                if (feature == "variables" && options->existe("keywords"))
                    definition.keywords["variable"] = stringList(options->obter("keywords"), "keywords");
                if (feature == "functions" && options->existe("keyword"))
                    definition.keywords["function"] = {requireText(options->obter("keyword"), "keyword")};
            }
            return Value::fromString(LanguageKit::featureStatusName(LanguageKit::featureStatus(feature)));
        }

        Value addKeyword(const CallArguments &args)
        {
            if (args.positional.size() != 1)
                throw std::runtime_error("ArgumentError: lang.keyword(nome, alias=...) espera um nome.");
            for (const auto &named : args.named)
                if (named.first != "alias")
                    throw std::runtime_error("ArgumentError: keyword não conhece '" + named.first + "'.");
            const std::string canonical = requireText(args.positional[0], "keyword");
            auto &aliases = definition.keywords[canonical];
            if (std::find(aliases.begin(), aliases.end(), canonical) == aliases.end())
                aliases.push_back(canonical);
            const auto alias = args.named.find("alias");
            if (alias != args.named.end())
                aliases.push_back(requireText(alias->second, "alias"));
            return Value::fromBoolean(true);
        }

        Value addOperator(const CallArguments &args)
        {
            if (args.positional.size() != 1)
                throw std::runtime_error("ArgumentError: lang.operator(símbolo, ...) espera um símbolo.");
            LanguageKit::OperatorDefinition value;
            value.symbol = requireText(args.positional[0], "operator");
            for (const auto &named : args.named)
            {
                if (named.first == "type" || named.first == "tipo")
                    value.type = requireText(named.second, named.first);
                else if (named.first == "associativity" || named.first == "associatividade")
                    value.associativity = requireText(named.second, named.first);
                else if (named.first == "precedence" || named.first == "precedencia")
                {
                    if (named.second.tipo != ValueType::NUMBER)
                        throw std::runtime_error("ArgumentError: precedence deve ser número.");
                    value.precedence = static_cast<int>(named.second.numero);
                }
                else
                    throw std::runtime_error("ArgumentError: operator não conhece '" + named.first + "'.");
            }
            definition.operators[value.symbol] = value;
            return Value::fromBoolean(true);
        }

        Value setComments(const CallArguments &args)
        {
            if (args.positional.size() != 1 || args.hasNamed() || args.positional[0].tipo != ValueType::OBJECT)
                throw std::runtime_error("ArgumentError: lang.comments() espera objeto com line.");
            definition.lineComment = objectText(args.positional[0].objeto, "line", definition.lineComment);
            return Value::fromBoolean(true);
        }

        Value setStrings(const CallArguments &args)
        {
            if (args.positional.size() != 1 || args.hasNamed())
                throw std::runtime_error("ArgumentError: lang.strings() espera uma lista.");
            definition.stringDelimiters = stringList(args.positional[0], "strings");
            return Value::fromBoolean(true);
        }

        Value getFeatureStatus(const CallArguments &args)
        {
            if (args.positional.size() != 1 || args.hasNamed())
                throw std::runtime_error("ArgumentError: featureStatus() espera um nome.");
            return Value::fromString(LanguageKit::featureStatusName(
                LanguageKit::featureStatus(requireText(args.positional[0], "featureStatus"))));
        }
    };

    LanguageKit::Definition definitionFromObject(Object *object)
    {
        if (!object)
            throw std::runtime_error("ArgumentError: compiler.create exige configuração.");
        LanguageKit::Definition definition;
        definition.name = objectText(object, "name", objectText(object, "nome"));
        definition.extension = objectText(object, "extension", objectText(object, "extensao"));
        definition.syntax = objectText(object, "syntax", "brace");
        definition.typing = objectText(object, "typing", "dynamic");
        definition.execution = objectText(object, "execution", "bytecode");
        if (object->existe("features"))
            for (const auto &feature : stringList(object->obter("features"), "features"))
                definition.features.insert(feature);
        LanguageKit::applyDefaults(definition);
        return definition;
    }
}

Module *CompilerModule::criar()
{
    auto *module = new Module("compiler");
    module->definirNativo("create", [](const std::vector<Value> &args)
                          {
        ModuleUtils::quantidade(args, 1, 1, "compiler.create");
        if (args[0].tipo != ValueType::OBJECT) throw std::runtime_error("ArgumentError: compiler.create exige objeto.");
        return Value::fromNative(std::make_shared<LanguageObject>(definitionFromObject(args[0].objeto))); });
    module->definirNativo("criar", [](const std::vector<Value> &args)
                          {
        ModuleUtils::quantidade(args, 1, 1, "compiler.criar");
        if (args[0].tipo != ValueType::OBJECT) throw std::runtime_error("ArgumentError: compiler.criar exige objeto.");
        return Value::fromNative(std::make_shared<LanguageObject>(definitionFromObject(args[0].objeto))); });
    module->definirNativo("language", [](const std::vector<Value> &args)
                          {
        ModuleUtils::quantidade(args, 1, 1, "compiler.language");
        LanguageKit::Definition definition; definition.name = ModuleUtils::texto(args, 0, "compiler.language");
        LanguageKit::applyDefaults(definition);
        return Value::fromNative(std::make_shared<LanguageObject>(definition)); });
    module->definirNativo("linguagem", [](const std::vector<Value> &args)
                          {
        ModuleUtils::quantidade(args, 1, 1, "compiler.linguagem");
        LanguageKit::Definition definition; definition.name = ModuleUtils::texto(args, 0, "compiler.linguagem");
        LanguageKit::applyDefaults(definition);
        return Value::fromNative(std::make_shared<LanguageObject>(definition)); });
    module->definirNativo("tokenize", [](const std::vector<Value> &args)
                          {
        ModuleUtils::quantidade(args, 1, 1, "compiler.tokenize");
        const std::string source = ModuleUtils::texto(args, 0, "compiler.tokenize");
        Lexer lexer(source);
        auto* list = new List();
        for (const Token& token : lexer.analisar())
        {
            auto* item = new Object();
            item->definir("type", Value::fromString(nomeToken(token.tipo)));
            item->definir("value", Value::fromString(token.lexema));
            item->definir("file", Value::fromString("<memory>"));
            item->definir("line", Value::fromNumber(token.linhaInicio));
            item->definir("column", Value::fromNumber(token.colunaInicio));
            item->definir("start", Value::fromNumber(static_cast<double>(token.inicio)));
            item->definir("end", Value::fromNumber(static_cast<double>(token.fim)));
            item->definir("tipo", item->obter("type"));
            item->definir("valor", item->obter("value"));
            item->definir("arquivo", item->obter("file"));
            item->definir("linha", item->obter("line"));
            item->definir("coluna", item->obter("column"));
            item->definir("inicio", item->obter("start"));
            item->definir("fim", item->obter("end"));
            list->adicionar(Value::fromObject(item));
        }
        return Value::fromLista(list); });
    module->definirNativo("featureStatus", [](const std::vector<Value> &args)
                          {
        ModuleUtils::quantidade(args, 1, 1, "compiler.featureStatus");
        return Value::fromString(LanguageKit::featureStatusName(
            LanguageKit::featureStatus(ModuleUtils::texto(args, 0, "compiler.featureStatus")))); });
    module->definirAliasNativo("tokenizar", "tokenize");
    module->definirAliasNativo("estadoRecurso", "featureStatus");
    return module;
}

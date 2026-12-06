#include "std/compiler/compiler_module.hpp"
#include "std/process/process_module.hpp"

#include "frontend/lexer/lexer.hpp"
#include "runtime/core/call_arguments.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/object.hpp"
#include "std/common/module_utils.hpp"
#include "tooling/language/language_kit.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <set>
#include <stdexcept>

namespace {
std::string requireText(const Value &value, const std::string &field) {
  if (value.tipo != ValueType::STRING)
    throw JLRuntimeError(JLErrorCode::ARGUMENT,
                         "ArgumentError: compiler exige texto em '" + field +
                             "'.");
  return value.texto;
}

std::string objectText(Object *object, const std::string &field,
                       const std::string &fallback = {}) {
  if (!object || !object->existe(field))
    return fallback;
  return requireText(object->obter(field), field);
}

std::vector<std::string> stringList(const Value &value,
                                    const std::string &field) {
  if (value.tipo != ValueType::LISTA || !value.lista)
    throw JLRuntimeError(JLErrorCode::ARGUMENT,
                         "ArgumentError: compiler exige lista em '" + field +
                             "'.");
  std::vector<std::string> result;
  for (const Value &item : value.lista->valores)
    result.push_back(requireText(item, field));
  return result;
}

class LanguageObject final : public NativeObject {
public:
  explicit LanguageObject(LanguageKit::Definition definition)
      : NativeObject("compiler.language"), definition(std::move(definition)) {
    LanguageKit::applyDefaults(this->definition);
  }

  std::string representar() const override {
    return "[Language " + definition.name + " " + definition.version + "]";
  }

  bool possuiPropriedade(const std::string &name) const override {
    return name == "name" || name == "nome" || name == "status";
  }

  Value obterPropriedade(const std::string &name) const override {
    if (name == "name" || name == "nome")
      return Value::fromString(definition.name);
    if (name == "status")
      return Value::fromString(built ? "BUILT" : "CONFIGURING");
    return NativeObject::obterPropriedade(name);
  }

  bool possuiMetodo(const std::string &name) const override {
    static const std::vector<std::string> methods{
        "extension",     "extensao",     "version",    "versao",
        "typing",        "tipagem",      "execution",  "execucao",
        "feature",       "recurso",      "keyword",    "palavraChave",
        "operator",      "operador",     "comments",   "comentarios",
        "strings",       "build",        "construir",  "featureStatus",
        "estadoRecurso", "capabilities", "capacidades"};
    return std::find(methods.begin(), methods.end(), name) != methods.end();
  }

  Value executarMetodoNomeado(const std::string &method,
                              const CallArguments &args) override {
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
    if (method == "capabilities" || method == "capacidades") {
      if (!args.positional.empty() || args.hasNamed())
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "capabilities nao recebe argumentos.", "compiler");
      auto result = std::make_shared<Object>();
      result->definir("artifactType", Value::fromString("language-definition"));
      result->definir("nativeExecutable", Value::fromBoolean(false));
      result->definir("built", Value::fromBoolean(built));
      auto features = std::make_shared<Object>();
      for (const auto &item : LanguageKit::featureMatrix())
        features->definir(
            item.first,
            Value::fromString(LanguageKit::featureStatusName(item.second)));
      result->definir("features", Value::fromOwnedObject(features));
      return Value::fromOwnedObject(result);
    }
    if (method == "featureStatus" || method == "estadoRecurso")
      return getFeatureStatus(args);
    if (method == "build" || method == "construir") {
      if (args.positional.size() > 1 || args.hasNamed())
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "lang.build aceita opcoes opcionais.",
                             "compiler.build");
      bool overwrite = false;
      if (!args.positional.empty()) {
        const auto options = args.positional[0];
        if (options.tipo != ValueType::OBJECT || !options.objeto)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "Opcoes devem ser objeto.", "compiler.build");
        bool found = false;
        for (const auto &field : options.objeto->itens()) {
          if ((field.first != "overwrite" && field.first != "sobrescrever") ||
              field.second.tipo != ValueType::BOOLEAN || found)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                                 "Opcao de sobrescrita invalida/duplicada.",
                                 "compiler.build");
          overwrite = field.second.booleano;
          found = true;
        }
      }
      const std::string path =
          LanguageKit::save(definition, std::filesystem::current_path(),
                            overwrite)
              .u8string();
      built = true;
      return Value::fromString(path);
    }
    return NativeObject::executarMetodoNomeado(method, args);
  }

private:
  LanguageKit::Definition definition;
  bool built = false;
  std::set<std::string> configuredOperators;

  Value setText(const CallArguments &args, std::string &target,
                const std::string &method) {
    if (args.positional.size() != 1 || args.hasNamed())
      throw JLRuntimeError(JLErrorCode::ARGUMENT, "ArgumentError: lang." +
                                                      method +
                                                      "() espera um texto.");
    target = requireText(args.positional[0], method);
    built = false;
    return Value::fromBoolean(true);
  }

  Value addFeature(const CallArguments &args) {
    if (args.positional.empty() || args.positional.size() > 2 ||
        args.hasNamed())
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ArgumentError: lang.feature(nome, opções?) recebeu "
                           "argumentos inválidos.");
    const std::string feature = requireText(args.positional[0], "feature");
    built = false;
    definition.features.insert(feature);
    if (args.positional.size() == 2) {
      if (args.positional[1].tipo != ValueType::OBJECT ||
          !args.positional[1].objeto)
        throw JLRuntimeError(
            JLErrorCode::ARGUMENT,
            "ArgumentError: opções de feature devem ser objeto.");
      Object *options = args.positional[1].objeto;
      if (feature == "variables" && options->existe("keywords"))
        definition.keywords["variable"] =
            stringList(options->obter("keywords"), "keywords");
      if (feature == "functions" && options->existe("keyword"))
        definition.keywords["function"] = {
            requireText(options->obter("keyword"), "keyword")};
    }
    return Value::fromString(
        LanguageKit::featureStatusName(LanguageKit::featureStatus(feature)));
  }

  Value addKeyword(const CallArguments &args) {
    if (args.positional.size() != 1)
      throw JLRuntimeError(
          JLErrorCode::ARGUMENT,
          "ArgumentError: lang.keyword(nome, alias=...) espera um nome.");
    for (const auto &named : args.named)
      if (named.first != "alias")
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "ArgumentError: keyword não conhece '" +
                                 named.first + "'.");
    const std::string canonical = requireText(args.positional[0], "keyword");
    auto &aliases = definition.keywords[canonical];
    if (std::find(aliases.begin(), aliases.end(), canonical) == aliases.end())
      aliases.push_back(canonical);
    const auto alias = args.named.find("alias");
    if (alias != args.named.end()) {
      const auto value = requireText(alias->second, "alias");
      for (const auto &group : definition.keywords)
        if (std::find(group.second.begin(), group.second.end(), value) !=
            group.second.end())
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "Alias de palavra-chave duplicado.",
                               "compiler.keyword");
      aliases.push_back(value);
    }
    built = false;
    return Value::fromBoolean(true);
  }

  Value addOperator(const CallArguments &args) {
    if (args.positional.size() != 1)
      throw JLRuntimeError(
          JLErrorCode::ARGUMENT,
          "ArgumentError: lang.operator(símbolo, ...) espera um símbolo.");
    LanguageKit::OperatorDefinition value;
    value.symbol = requireText(args.positional[0], "operator");
    std::set<std::string> names;
    for (const auto &named : args.named) {
      auto key = named.first;
      if (key == "tipo")
        key = "type";
      if (key == "associatividade")
        key = "associativity";
      if (key == "precedencia")
        key = "precedence";
      if (!names.insert(key).second)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "Opcao de operador duplicada.",
                             "compiler.operator");
      if (named.first == "type" || named.first == "tipo")
        value.type = requireText(named.second, named.first);
      else if (named.first == "associativity" ||
               named.first == "associatividade")
        value.associativity = requireText(named.second, named.first);
      else if (named.first == "precedence" || named.first == "precedencia") {
        if (named.second.tipo != ValueType::NUMBER)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "ArgumentError: precedence deve ser número.");
        if (!std::isfinite(named.second.numero) ||
            std::floor(named.second.numero) != named.second.numero ||
            named.second.numero < 1 || named.second.numero > 1000)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "Precedencia deve ser inteiro 1..1000.",
                               "compiler.operator");
        value.precedence = static_cast<int>(named.second.numero);
      } else
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "ArgumentError: operator não conhece '" +
                                 named.first + "'.");
    }
    if (!configuredOperators.insert(value.symbol).second)
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "Operador explicitamente duplicado.",
                           "compiler.operator");
    definition.operators[value.symbol] = value;
    built = false;
    return Value::fromBoolean(true);
  }

  Value setComments(const CallArguments &args) {
    if (args.positional.size() != 1 || args.hasNamed() ||
        args.positional[0].tipo != ValueType::OBJECT)
      throw JLRuntimeError(
          JLErrorCode::ARGUMENT,
          "ArgumentError: lang.comments() espera objeto com line.");
    built = false;
    definition.lineComment =
        objectText(args.positional[0].objeto, "line", definition.lineComment);
    return Value::fromBoolean(true);
  }

  Value setStrings(const CallArguments &args) {
    if (args.positional.size() != 1 || args.hasNamed())
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ArgumentError: lang.strings() espera uma lista.");
    built = false;
    definition.stringDelimiters = stringList(args.positional[0], "strings");
    return Value::fromBoolean(true);
  }

  Value getFeatureStatus(const CallArguments &args) {
    if (args.positional.size() != 1 || args.hasNamed())
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ArgumentError: featureStatus() espera um nome.");
    return Value::fromString(
        LanguageKit::featureStatusName(LanguageKit::featureStatus(
            requireText(args.positional[0], "featureStatus"))));
  }
};

LanguageKit::Definition definitionFromObject(Object *object) {
  if (!object)
    throw JLRuntimeError(JLErrorCode::ARGUMENT,
                         "ArgumentError: compiler.create exige configuração.");
  std::set<std::string> seen;
  const std::map<std::string,std::string> aliases={{"nome","name"},{"extensao","extension"},{"versao","version"},{"sintaxe","syntax"},{"tipagem","typing"},{"execucao","execution"},{"recursos","features"}};
  const std::set<std::string> allowed={"name","extension","version","syntax","typing","execution","features"};
  for(const auto& field:object->itens()){const auto alias=aliases.find(field.first);const auto canonical=alias==aliases.end()?field.first:alias->second;if(!allowed.count(canonical)||!seen.insert(canonical).second)throw JLRuntimeError(JLErrorCode::ARGUMENT,"Configuracao desconhecida ou alias duplicado.","compiler.create");}
  LanguageKit::Definition definition;
  definition.name = objectText(object, "name", objectText(object, "nome"));
  definition.extension =
      objectText(object, "extension", objectText(object, "extensao"));
  definition.syntax = objectText(object, "syntax", objectText(object,"sintaxe","brace"));
  definition.typing = objectText(object, "typing", objectText(object,"tipagem","dynamic"));
  definition.execution = objectText(object, "execution",
                                    objectText(object, "execucao", "bytecode"));
  definition.version =
      objectText(object, "version", objectText(object, "versao", "0.1.0"));
  if (object->existe("features"))
    for (const auto &feature :
         stringList(object->obter("features"), "features"))
      definition.features.insert(feature);
  LanguageKit::applyDefaults(definition);
  return definition;
}
} // namespace

Module *CompilerModule::criar() {
  auto *module = new Module("compiler");
  module->definirNativo("create", [](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 1, 1, "compiler.create");
    if (args[0].tipo != ValueType::OBJECT)
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ArgumentError: compiler.create exige objeto.");
    return Value::fromNative(
        std::make_shared<LanguageObject>(definitionFromObject(args[0].objeto)));
  });
  module->definirAliasNativo("criar", "create");
  module->definirNativo("language", [](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 1, 1, "compiler.language");
    LanguageKit::Definition definition;
    definition.name = ModuleUtils::texto(args, 0, "compiler.language");
    LanguageKit::applyDefaults(definition);
    return Value::fromNative(std::make_shared<LanguageObject>(definition));
  });
  module->definirAliasNativo("linguagem", "language");
  module->definirNativo("tokenize", [](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 1, 1, "compiler.tokenize");
    const std::string source = ModuleUtils::texto(args, 0, "compiler.tokenize");
    Lexer lexer(source);
    auto list = std::make_shared<List>();
    for (const Token &token : lexer.analisar()) {
      auto item = std::make_shared<Object>();
      item->definir("type", Value::fromString(nomeToken(token.tipo)));
      item->definir("value", Value::fromString(token.lexema));
      item->definir("file", Value::fromString("<memory>"));
      item->definir("line", Value::fromNumber(token.linhaInicio));
      item->definir("column", Value::fromNumber(token.colunaInicio));
      item->definir("start",
                    Value::fromNumber(static_cast<double>(token.inicio)));
      item->definir("end", Value::fromNumber(static_cast<double>(token.fim)));
      item->definir("tipo", item->obter("type"));
      item->definir("valor", item->obter("value"));
      item->definir("arquivo", item->obter("file"));
      item->definir("linha", item->obter("line"));
      item->definir("coluna", item->obter("column"));
      item->definir("inicio", item->obter("start"));
      item->definir("fim", item->obter("end"));
      list->adicionar(Value::fromOwnedObject(item));
    }
    return Value::fromOwnedLista(list);
  });
  module->definirNativo("featureStatus", [](const std::vector<Value> &args) {
    ModuleUtils::quantidade(args, 1, 1, "compiler.featureStatus");
    return Value::fromString(
        LanguageKit::featureStatusName(LanguageKit::featureStatus(
            ModuleUtils::texto(args, 0, "compiler.featureStatus"))));
  });
  module->definirNativo("executarCodigo", [](const std::vector<Value>& args) {
    std::unique_ptr<Module> process(ProcessModule::criar());
    return process->executarNativo("executarCodigo",args);
  });
  module->definirAliasNativo("runCode", "executarCodigo");
  module->definirAliasNativo("tokenizar", "tokenize");
  module->definirAliasNativo("estadoRecurso", "featureStatus");
  return module;
}

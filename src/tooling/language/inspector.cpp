#include "tooling/language/inspector.hpp"
#include "compiler/cpp_generator.hpp"
#include "diagnostics/jerror.hpp"
#include "frontend/lexer/lexer.hpp"
#include "frontend/parser/parser.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/modules/integration_registry.hpp"
#include "runtime/modules/library_manifest.hpp"
#include "tooling/language/inspector_ast.hpp"
#include "tooling/language/native_metadata.hpp"
#include "tooling/package/package_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>

namespace jls::inspection {
namespace fs = std::filesystem;
namespace {
Value field(const Value &v, const std::string &name) {
  return v.tipo == ValueType::OBJECT && v.objeto && v.objeto->existe(name)
             ? v.objeto->obter(name)
             : Value::null();
}
std::string text(const Value &v) {
  return v.tipo == ValueType::STRING ? v.texto : std::string{};
}
std::vector<Value> list(const Value &v) {
  return v.tipo == ValueType::LISTA && v.lista ? v.lista->valores
                                               : std::vector<Value>{};
}
std::vector<std::string> keys(const Value &v) {
  std::vector<std::string> out;
  if (v.tipo == ValueType::OBJECT && v.objeto)
    for (auto &p : v.objeto->itens())
      out.push_back(p.first);
  return out;
}
const Value &catalog() {
  static Value data = [] {
    packages::JsonDocument doc(metadata::inspectionCatalog());
    return doc.value;
  }();
  return data;
}
std::size_t distance(const std::string &a, const std::string &b) {
  if (a.size() > 128 || b.size() > 128)
    return 129;
  std::vector<std::vector<std::size_t>> d(
      a.size() + 1, std::vector<std::size_t>(b.size() + 1));
  for (std::size_t i = 0; i <= a.size(); ++i)
    d[i][0] = i;
  for (std::size_t j = 0; j <= b.size(); ++j)
    d[0][j] = j;
  for (std::size_t i = 1; i <= a.size(); ++i)
    for (std::size_t j = 1; j <= b.size(); ++j) {
      d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1,
                          d[i - 1][j - 1] + (a[i - 1] != b[j - 1])});
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
        d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
    }
  return d.back().back();
}
std::vector<std::string> suggestions(const std::string &name,
                                     const std::vector<std::string> &names) {
  std::size_t best = 3;
  std::vector<std::string> out;
  for (auto &s : names) {
    auto n = distance(name, s);
    if (n < best) {
      best = n;
      out.clear();
    }
    if (n == best && n <= 2)
      out.push_back(s);
  }
  std::sort(out.begin(), out.end());
  if (out.size() > 5)
    out.resize(5);
  return out;
}
struct Unit {
  fs::path path;
  std::string source;
  std::vector<Token> tokens;
  std::unique_ptr<Parser> parser;
  std::vector<ASTNode *> tree;
  std::vector<libraries::Binding> bindings;
  std::shared_ptr<List> symbols = std::make_shared<List>();
  std::size_t cursor = 0;
  const Token *anchor(const std::string &name) {
    for (std::size_t i = cursor; i < tokens.size(); ++i)
      if (tokens[i].lexema == name) {
        cursor = i + 1;
        return &tokens[i];
      }
    return nullptr;
  }
};
struct Type {
  std::string name;
  Value schema = Value::null();
  std::vector<std::string> parameters;
  std::size_t minimum = 0, maximum = 0;
  bool function = false, native = false;
  Type(std::string name = {}) : name(std::move(name)) {}
};
Type nativeType(Value node) {
  Type t;
  t.schema = node;
  t.native = true;
  const auto kind = text(field(node, "kind"));
  t.name = kind == "module" ? "module" : text(field(node, "returnType"));
  if (kind == "function" || kind == "method")
    t.function = true;
  if (kind == "property" || kind == "constant")
    t.name = text(field(node, "valueType")).empty()
                 ? text(field(node, "returnType"))
                 : text(field(node, "valueType"));
  return t;
}
Type functionType(const std::vector<std::string> &p,
                  const std::vector<ASTNode *> &defaults) {
  Type t;
  t.function = true;
  t.parameters = p;
  t.minimum = t.maximum = p.size();
  for (std::size_t i = 0; i < defaults.size(); ++i)
    if (defaults[i])
      t.minimum = std::min(t.minimum, i);
  return t;
}
std::string normalized(std::string name) {
  if (name == "String" || name == "STRING" || name == "str" || name == "text")
    return "string";
  if (name == "NUMBER" || name == "Number" || name == "int" || name == "float")
    return "number";
  if (name == "BOOLEAN" || name == "Boolean" || name == "bool")
    return "boolean";
  if (name == "LISTA" || name == "List" || name == "array")
    return "list";
  if (name == "Object" || name == "OBJECT")
    return "object";
  return name;
}
class Analyzer {
  Options options;
  std::map<std::string, std::unique_ptr<Unit>> units;
  std::set<std::string> active, visited;
  std::vector<std::map<std::string, Type>> scopes;
  // Native globals live in the outer lookup scope, but they are not source
  // declarations. A program may deliberately shadow one without producing a
  // misleading "redeclared" warning.
  std::vector<std::set<std::string>> declarations;
  std::map<std::string, Type> fileAliases;
  std::size_t fileDepth = 0;
  std::shared_ptr<List> diagnostics = std::make_shared<List>(),
                        files = std::make_shared<List>();
  std::size_t bytes = 0, errors = 0;
  Unit *current = nullptr;
  void diagnose(const std::string &code, const std::string &message,
                const Token *token = nullptr,
                const std::string &severity = "error",
                std::vector<std::string> hints = {}) {
    auto o = std::make_shared<Object>();
    o->definir("code", Value::fromString(code));
    o->definir("severity", Value::fromString(severity));
    o->definir("message", Value::fromString(message));
    o->definir("file", Value::fromString(current ? current->path.u8string()
                                                 : "<project>"));
    o->definir("line", Value::fromNumber(token ? token->linhaInicio : 0));
    o->definir("column", Value::fromNumber(token ? token->colunaInicio : 0));
    o->definir("start",
               token ? Value::fromNumber(token->inicio) : Value::null());
    o->definir("end", token ? Value::fromNumber(token->fim) : Value::null());
    auto s = std::make_shared<List>();
    for (auto &h : hints)
      s->adicionar(Value::fromString(h));
    o->definir("suggestions", Value::fromOwnedLista(std::move(s)));
    diagnostics->adicionar(Value::fromOwnedObject(std::move(o)));
    if (severity == "error")
      ++errors;
  }
  void exception(const std::exception &e) {
    const auto *typed = dynamic_cast<const JLRuntimeError *>(&e);
    auto d = typed ? JLError::analisar(*typed,
                                       current ? current->path.u8string() : "")
                   : JLError::analisar(e.what(),
                                       current ? current->path.u8string() : "");
    Token point(TokenType::DESCONHECIDO, "", d.linha, d.coluna);
    point.linhaInicio = d.linha;
    point.colunaInicio = d.coluna;
    diagnose(JLError::identificador(d.code), e.what(),
             d.linha ? &point : nullptr, "error",
             d.sugestao.empty() ? std::vector<std::string>{}
                                : std::vector<std::string>{d.sugestao});
  }
  void globals() {
    scopes.clear();
    declarations.clear();
    scopes.emplace_back();
    declarations.emplace_back();
    for (auto &name : keys(field(catalog(), "builtins")))
      scopes[0][name] = nativeType(field(field(catalog(), "builtins"), name));
    for (auto &v : list(field(catalog(), "globals")))
      if (!scopes[0].count(text(v)))
        scopes[0][text(v)] = {};
    auto roots = field(catalog(), "globalRoots");
    for (auto &name : keys(roots))
      scopes[0][name] = nativeType(
          field(field(catalog(), "roots"), text(field(roots, name))));
    scopes[0]["PI"].name = "number";
    scopes[0]["E"].name = "number";
  }
  Type *bindingFor(const std::string &name) {
    for (std::size_t depth = scopes.size(); depth > 0; --depth) {
      if (depth == fileDepth) {
        auto alias = fileAliases.find(name);
        if (alias != fileAliases.end()) return &alias->second;
      }
      auto binding = scopes[depth-1].find(name);
      if (binding != scopes[depth-1].end()) return &binding->second;
    }
    return nullptr;
  }
  Type lookup(const std::string &name, const Token *point) {
    if (auto binding = bindingFor(name)) return *binding;
    std::vector<std::string> names;
    for (auto &s : scopes)
      for (auto &p : s)
        names.push_back(p.first);
    auto hints = suggestions(name, names);
    if (field(field(catalog(), "roots"), name).tipo != ValueType::NULL_VALUE)
      hints.push_back("import #" + name);
    diagnose("JL009", "Simbolo nao resolvido estaticamente: " + name, point,
             "error", hints);
    return {};
  }
  bool hasModule(const std::string &name) {
    const auto schema = field(field(catalog(), "roots"), name);
    if (!schema.objeto) return false;
    const auto matches = [&](const auto &entry) {
      auto *visible = bindingFor(entry.first);
      return visible && visible->name == "module" && visible->schema.objeto == schema.objeto;
    };
    if (std::any_of(fileAliases.begin(), fileAliases.end(), matches)) return true;
    for (const auto &scope : scopes)
      if (std::any_of(scope.begin(), scope.end(), matches)) return true;
    return false;
  }
  void dependencies(const Value &schema, const std::string &key, const Token *point) {
    for (const auto &module : list(field(schema, key)))
      if (!hasModule(text(module)))
        diagnose(text(module) == "fl" ? "JLS-AUDIO-002" : "JLS-AUDIO-001",
                 "Operacao musical requer #" + text(module), point, "error", {"import [#fl, #audio]"});
  }
  Type member(Type owner, const std::string &name, const Token *point, bool quiet=false) {
    Value members = field(owner.schema, "children");
    auto tag = normalized(owner.name);
    if (owner.name != "module") {
      const std::map<std::string, std::string> primitives{{"string", "String"},
                                                          {"list", "List"},
                                                          {"object", "Object"},
                                                          {"number", "Number"}};
      const auto key = primitives.count(tag) ? primitives.at(tag) : tag;
      auto type = field(field(catalog(), "types"), key);
      if (type.tipo != ValueType::NULL_VALUE)
        members = field(type, "children");
    }
    auto result = field(members, name);
    if (result.tipo != ValueType::NULL_VALUE)
      return nativeType(result);
    if (!quiet && tag != "object" && members.tipo == ValueType::OBJECT)
      diagnose("JL009", "Membro nao registrado: " + name, point, "error",
               suggestions(name, keys(members)));
    return {};
  }
  Type call(Type callee, const std::vector<ASTNode *> &args,
            const std::vector<NamedArgumentNode *> &named, const Token *point,
            const Type *injected = nullptr) {
    dependencies(callee.schema,"requires",point);
    std::vector<Type> values;
    if (injected)
      values.push_back(*injected);
    for (auto a : args)
      values.push_back(infer(a));
    for (auto n : named)
      infer(n->valor);
    if (!callee.function) {
      if (!callee.name.empty() && callee.name != "module")
        diagnose("JL004", "O valor conhecido nao e chamavel.", point);
      return {};
    }
    std::size_t minimum = callee.minimum, maximum = callee.maximum;
    bool known = !callee.native, variadic = false;
    std::vector<Value> params;
    if (callee.native) {
      params = list(field(callee.schema, "parameters"));
      auto lo = field(callee.schema, "minArgs"),
           hi = field(callee.schema, "maxArgs");
      known = lo.tipo == ValueType::NUMBER && hi.tipo == ValueType::NUMBER;
      if (known) {
        minimum = static_cast<std::size_t>(lo.numero);
        maximum = static_cast<std::size_t>(hi.numero);
      }
      auto v = field(callee.schema, "variadic");
      variadic = v.tipo == ValueType::BOOLEAN && v.booleano;
    }
    const auto count = values.size() + named.size();
    if (known && (count < minimum || (!variadic && count > maximum)))
      diagnose("JL013",
               "Quantidade de argumentos: recebido " + std::to_string(count) +
                   ", esperado " + std::to_string(minimum) + ".." +
                   std::to_string(maximum) + ".",
               point);
    std::set<std::string> bound;
    for (auto n : named) {
      bool found = false;
      std::size_t index = 0;
      if (callee.native)
        for (std::size_t j = 0; j < params.size(); ++j) {
          auto &p = params[j];
          if (text(field(p, "name")) == n->nome) {
            found = true;
            index = j;
          }
          for (auto &alias : list(field(p, "aliases")))
            if (text(alias) == n->nome) {
              found = true;
              index = j;
            }
        }
      else
        for (std::size_t j = 0; j < callee.parameters.size(); ++j)
          if (callee.parameters[j] == n->nome) {
            found = true;
            index = j;
          }
      if (known && (!found || index < values.size() ||
                    !bound.insert(std::to_string(index)).second))
        diagnose("JL013",
                 "Argumento nomeado desconhecido ou duplicado: " + n->nome,
                 point);
    }
    for (std::size_t i = 0; i < std::min(values.size(), params.size()); ++i) {
      const auto expected = text(field(params[i], "type"));
      const auto actual = normalized(values[i].name);
      if (actual.empty() || expected.empty() || expected == "any" ||
          expected == "ANY" || expected.find('|') != std::string::npos)
        continue;
      const auto want = normalized(expected);
      if ((want == "string" || want == "number" || want == "boolean" ||
           want == "list" || want == "object") &&
          actual != want)
        diagnose("JL004",
                 "Tipo estatico incompativel no argumento " +
                     std::to_string(i + 1) + ": " + actual + "; esperado " +
                     want + ".",
                 point);
    }
    Type result;
    result.name = callee.name;
    return result;
  }
  void imported(ImportNode *node) {
    const auto &spec = node->pacote;
    const Token *point = current->anchor(
        !spec.empty() && spec[0] == '#' ? spec.substr(1) : spec);
    if (!spec.empty() && spec[0] == '#') {
      const auto name = spec.substr(1);
      auto schema = field(field(catalog(), "roots"), name);
      if (schema.tipo == ValueType::NULL_VALUE) {
        diagnose("JL002", "Modulo oficial nao registrado: " + spec, point,
                 "error", suggestions(name, keys(field(catalog(), "roots"))));
        return;
      }
      const auto &alias = node->apelido.empty() ? name : node->apelido;
      if (scopes.size() != fileDepth || !fileAliases.count(alias))
        scopes.back()[alias] = nativeType(schema);
      return;
    }
    const bool source = fs::u8path(spec).extension() == ".jls" ||
                        spec.find_first_of("/\\") != std::string::npos ||
                        (!spec.empty() && spec[0] == '.');
    if (!source) {
      if (field(field(catalog(), "roots"), spec).tipo !=
          ValueType::NULL_VALUE) {
        diagnose("JL010", "Import oficial exige #: " + spec, point, "error",
                 {"import #" + spec});
        return;
      }
      const auto provider = packages::IntegrationRegistry::module(
          spec, current->path.parent_path());
      if (!provider) {
        diagnose("JL002", "Modulo externo nao instalado: " + spec, point);
        return;
      }
      scopes.back()[node->apelido.empty() ? spec : node->apelido] = {};
      load(provider->entry);
      return;
    }
    auto path = fs::u8path(spec);
    if (path.is_relative())
      path = current->path.parent_path() / path;
    if (!node->apelido.empty() && path.extension()==".jls") {
      // A source module sees globals, not the caller's local variables.
      auto savedScopes=scopes;auto savedDeclarations=declarations;auto savedVisited=visited;
      scopes.resize(1);declarations.resize(1);scopes.emplace_back();declarations.emplace_back();visited.clear();
      try {load(path);} catch (...) {scopes=std::move(savedScopes);declarations=std::move(savedDeclarations);visited=std::move(savedVisited);throw;}
      scopes=std::move(savedScopes);declarations=std::move(savedDeclarations);visited=std::move(savedVisited);
      scopes.back()[node->apelido]=Type{"module"};
      declarations.back().insert(node->apelido);
    } else {
      if(!node->apelido.empty())diagnose("JL010","Manifesto JLB define seus proprios aliases.",point);
      load(path);
    }
  }
  void sequence(const std::vector<ASTNode *> &nodes) {
    for (auto n : nodes)
      if (n->tipo == NodeType::FUNCTION) {
        auto f = static_cast<FunctionNode *>(n);
        scopes.back()[f->nome] = functionType(f->parametros, f->valoresPadrao);
        declarations.back().insert(f->nome);
      }
    bool terminated = false;
    for (auto n : nodes) {
      if (terminated && options.deep)
        diagnose("JL-INSPECT-UNREACHABLE",
                 "Codigo apos transferencia incondicional de controle.",
                 nullptr, "warning");
      infer(n);
      if (n->tipo == NodeType::RETURN || n->tipo == NodeType::THROW ||
          n->tipo == NodeType::BREAK || n->tipo == NodeType::CONTINUE)
        terminated = true;
    }
  }
  void functionBody(const std::vector<std::string> &p,
                    const std::vector<ASTNode *> &defaults, ASTNode *body) {
    scopes.emplace_back();
    declarations.emplace_back();
    for (std::size_t i = 0; i < p.size(); ++i) {
      symbol(p[i],"parameter",current->anchor(p[i]));
      if (i < defaults.size() && defaults[i])
        infer(defaults[i]);
      scopes.back()[p[i]] = {};
      declarations.back().insert(p[i]);
    }
    infer(body);
    scopes.pop_back();
    declarations.pop_back();
  }
  void symbol(const std::string &name, const std::string &kind, const Token *location) {
    if (!options.symbols || !location) return;
    auto row = std::make_shared<Object>();
    row->definir("name", Value::fromString(name));
    row->definir("kind", Value::fromString(kind));
    row->definir("line", Value::fromNumber(location->linhaInicio));
    row->definir("column", Value::fromNumber(location->colunaInicio));
    current->symbols->adicionar(Value::fromOwnedObject(std::move(row)));
  }
  Type infer(ASTNode *n) {
    if (!n)
      return {};
    if (!options.deep) {
      if (n->tipo == NodeType::IMPORT)
        imported(static_cast<ImportNode *>(n));
      else
        for (auto c : children(n))
          infer(c);
      return {};
    }
    switch (n->tipo) {
    case NodeType::NUMBER:
      return Type{"number"};
    case NodeType::STRING:
      return Type{"string"};
    case NodeType::BOOLEAN:
      return Type{"boolean"};
    case NodeType::NULL_NODE:
      return Type{"null"};
    case NodeType::IDENTIFIER: {
      auto name = static_cast<IdentifierNode *>(n)->nome;
      auto p = current->anchor(name);
      return lookup(name, p);
    }
    case NodeType::VARIABLE: {
      auto p = static_cast<VariableNode *>(n);
      auto location = current->anchor(p->nome);
      symbol(p->nome,"variable",location);
      auto type = infer(p->valor);
      if (declarations.back().count(p->nome))
        diagnose("JL-INSPECT-SCOPE",
                 "Nome ja declarado neste escopo: " + p->nome, location,
                 "warning");
      scopes.back()[p->nome] = type;
      declarations.back().insert(p->nome);
      return type;
    }
    case NodeType::MEMBER: {
      auto p = static_cast<MemberNode *>(n);
      auto owner = infer(p->objeto);
      return member(owner, p->nome, current->anchor(p->nome));
    }
    case NodeType::CALL: {
      auto p = static_cast<CallNode *>(n);
      auto location = current->anchor(p->nome);
      auto target = lookup(p->nome, location);
      return call(target, p->argumentos, p->argumentosNomeados, location);
    }
    case NodeType::METHOD_CALL: {
      auto p = static_cast<MethodCallNode *>(n);
      auto owner = infer(p->objeto);
      auto location = current->anchor(p->metodo);
      auto target = member(owner, p->metodo, location);
      if (!target.function && owner.name == "module") {
        auto c = field(target.schema, "call");
        if (c.tipo != ValueType::NULL_VALUE)
          target = nativeType(c);
      }
      return call(target, p->argumentos, p->argumentosNomeados, location);
    }
    case NodeType::FUNCTION: {
      auto p = static_cast<FunctionNode *>(n);
      symbol(p->nome,"function",current->anchor(p->nome));
      functionBody(p->parametros, p->valoresPadrao, p->corpo);
      return functionType(p->parametros, p->valoresPadrao);
    }
    case NodeType::FUNCTION_EXPRESSION: {
      auto p = static_cast<FunctionExpressionNode *>(n);
      functionBody(p->parametros, p->valoresPadrao, p->corpo);
      return functionType(p->parametros, p->valoresPadrao);
    }
    case NodeType::BLOCK:
      scopes.emplace_back();
      declarations.emplace_back();
      sequence(static_cast<BlockNode *>(n)->comandos);
      scopes.pop_back();
      declarations.pop_back();
      return {};
    case NodeType::IMPORT:
      imported(static_cast<ImportNode *>(n));
      return {};
    case NodeType::LIST:
      for (auto c : children(n))
        infer(c);
      return Type{"list"};
    case NodeType::OBJECT:
      for (auto &p : static_cast<ObjectNode *>(n)->propriedades) {
        current->anchor(p.first);
        infer(p.second);
      }
      return Type{"object"};
    case NodeType::BINARY: {
      auto p = static_cast<BinaryNode *>(n);
      if (p->operador == "=" && p->esquerda->tipo == NodeType::IDENTIFIER) {
        auto name = static_cast<IdentifierNode *>(p->esquerda)->nome;
        auto location = current->anchor(name);
        lookup(name, location);
        auto type = infer(p->direita);
        if (auto binding = bindingFor(name)) *binding = type;
        return type;
      }
      auto a = infer(p->esquerda), b = infer(p->direita);
      return a.name == b.name ? a : Type{};
    }
    case NodeType::UNARY:
      return infer(static_cast<UnaryNode *>(n)->expressao);
    case NodeType::EXTRACT: {
      auto p = static_cast<ExtractNode *>(n);
      for (auto &name : p->names) {
        symbol(name,"variable",current->anchor(name));
        scopes.back()[name] = {};
        declarations.back().insert(name);
      }
      infer(p->source);
      return {};
    }
    case NodeType::PIPELINE: {
      auto p = static_cast<PipelineNode *>(n);
      auto value = infer(p->input);
      for (auto &stage : p->stages) {
        if (stage.target->tipo == NodeType::CALL || stage.target->tipo == NodeType::IDENTIFIER) {
          const auto *c = stage.target->tipo == NodeType::CALL ? static_cast<CallNode *>(stage.target) : nullptr;
          const auto &name = c ? c->nome : static_cast<IdentifierNode *>(stage.target)->nome;
          const std::vector<ASTNode *> noArgs;
          const std::vector<NamedArgumentNode *> noNamed;
          const auto &args = c ? c->argumentos : noArgs;
          const auto &named = c ? c->argumentosNomeados : noNamed;
          auto location = current->anchor(name);
          auto *binding = bindingFor(name);
          auto adapter = member(value, name == "limparEspacos" ? "aparar" : name, location, true);
          const bool core = binding && scopes.front().count(name) && binding == &scopes.front().at(name) &&
                            !declarations.front().count(name);
          const bool nativeReceiver = !value.name.empty() && normalized(value.name) != "list" &&
                                      normalized(value.name) != "object" && normalized(value.name) != "string";
          if (adapter.function && (!binding || (core && nativeReceiver))) {
            dependencies(adapter.schema,"pipelineRequires",location);
            const auto next = call(adapter,args,named,location);
            if (!field(adapter.schema,"pipelineReturnsReceiver").booleano && !field(adapter.schema,"mutates").booleano)
              value = next;
          } else {
            value = call(binding ? *binding : lookup(name,location),args,named,location,&value);
          }
        } else if (stage.target->tipo == NodeType::METHOD_CALL) {
          auto c = static_cast<MethodCallNode *>(stage.target);
          auto owner = infer(c->objeto);
          auto location = current->anchor(c->metodo);
          value = call(member(owner, c->metodo, location), c->argumentos,
                       c->argumentosNomeados, location, &value);
        } else {
          auto target = infer(stage.target);
          value = call(target, {}, {}, nullptr, &value);
        }
      }
      return value;
    }
    case NodeType::TRY: {
      auto p = static_cast<TryNode *>(n);
      infer(p->body);
      scopes.emplace_back();
      declarations.emplace_back();
      if (!p->errorName.empty())
        scopes.back()[p->errorName] = {};
      if (!p->errorName.empty())
        declarations.back().insert(p->errorName);
      infer(p->handler);
      scopes.pop_back();
      declarations.pop_back();
      infer(p->finalizer);
      return {};
    }
    case NodeType::FOR: {
      scopes.emplace_back();
      declarations.emplace_back();
      for (auto c : children(n))
        infer(c);
      scopes.pop_back();
      declarations.pop_back();
      return {};
    }
    default:
      for (auto c : children(n))
        infer(c);
      return {};
    }
  }
  Unit *parse(const fs::path &path, const std::string *source = nullptr) {
    const auto key = path.u8string();
    if (units.count(key))
      return units.at(key).get();
    if (units.size() >= options.maxFiles)
      throw std::runtime_error(
          "InspectorResourceError: limite de arquivos excedido.");
    auto unit = std::make_unique<Unit>();
    unit->path = path;
    unit->source = source ? *source : packages::readText(path, 4 * 1024 * 1024);
    bytes += unit->source.size();
    if (bytes > options.maxBytes)
      throw std::runtime_error(
          "InspectorResourceError: limite agregado de fonte excedido.");
    auto *p = unit.get();
    units[key] = std::move(unit);
    auto *previous = current;
    current = p;
    try {
      Lexer lexer(p->source);
      p->tokens = lexer.analisar();
      p->parser = std::make_unique<Parser>(p->tokens);
      p->tree = p->parser->analisar();
      if (options.backend == "native") {
        CppGenerator generator;
        generator.gerar(p->tree);
      } else if (options.backend != "interpreter" &&
                 options.backend != "packaged")
        throw std::runtime_error(
            "InspectorBackendError: backend nao registrado: " +
            options.backend);
    } catch (const std::exception &e) {
      exception(e);
      p->tree.clear();
    }
    current = previous;
    return p;
  }
  void visit(Unit *unit) {
    auto key = unit->path.u8string();
    if (active.count(key)) {
      diagnose("JL010", "Ciclo de imports: " + key);
      return;
    }
    if (!visited.insert(key).second)
      return;
    const auto previousDepth = fileDepth;
    auto previousAliases = std::move(fileAliases);
    fileAliases.clear();
    fileDepth = scopes.size();
    active.insert(key);
    auto *previous = current;
    current = unit;
    unit->cursor = 0;
    if (fs::is_regular_file(unit->path)) {
      try {
        unit->bindings = libraries::bindingsFor(unit->path, unit->tree);
        for (const auto &binding : unit->bindings) {
          const auto schema = field(field(catalog(), "roots"), binding.module);
          if (schema.tipo == ValueType::NULL_VALUE)
            diagnose("JL002", "Modulo do manifesto nao registrado: #" + binding.module);
          else fileAliases[binding.alias] = nativeType(schema);
        }
      } catch (const std::exception &e) { exception(e); }
    }
    sequence(unit->tree);
    fileAliases = std::move(previousAliases);
    fileDepth = previousDepth;
    current = previous;
    active.erase(key);
  }
  void load(const fs::path &path) {
    const auto canonical = fs::weakly_canonical(fs::absolute(path));
    if (canonical.extension() != ".jls" || !fs::is_regular_file(canonical)) {
      diagnose("JL005", "Fonte importada nao encontrada: " + path.u8string());
      return;
    }
    visit(parse(canonical));
  }

public:
  explicit Analyzer(Options options) : options(std::move(options)) {}
  Result run(const std::vector<fs::path> &entries,
             const std::string *memory = nullptr) {
    for (auto &entry : entries) {
      globals();
      visited.clear();
      active.clear();
      try {
        visit(parse(entry, memory));
      } catch (const std::exception &e) {
        exception(e);
      }
    }
    Result result;
    for (auto &p : units) {
      result.files.push_back(p.second->path);
      if (!p.second->bindings.empty()) result.manifestBindings.emplace(p.second->path, p.second->bindings);
      auto o = std::make_shared<Object>();
      o->definir("path", Value::fromString(p.first));
      if (options.symbols) o->definir("symbols",Value::fromOwnedLista(p.second->symbols));
      if (options.tokens) {
        auto t = std::make_shared<List>();
        for (auto &token : p.second->tokens)
          t->adicionar(tokenValue(token, p.first));
        o->definir("tokens", Value::fromOwnedLista(std::move(t)));
      }
      if (options.ast) {
        auto t = std::make_shared<List>();
        for (auto n : p.second->tree)
          t->adicionar(astValue(n));
        o->definir("ast", Value::fromOwnedLista(std::move(t)));
      }
      files->adicionar(Value::fromOwnedObject(std::move(o)));
    }
    auto o = std::make_shared<Object>();
    o->definir("schemaVersion", Value::fromNumber(1));
    o->definir("success", Value::fromBoolean(errors == 0));
    o->definir("staticOnly", Value::fromBoolean(true));
    o->definir("backend", Value::fromString(options.backend));
    o->definir("deep", Value::fromBoolean(options.deep));
    o->definir("files", Value::fromOwnedLista(files));
    o->definir("diagnostics", Value::fromOwnedLista(diagnostics));
    o->definir("errors", Value::fromNumber(errors));
    o->definir("warnings",
               Value::fromNumber(diagnostics->valores.size() - errors));
    result.report = Value::fromOwnedObject(std::move(o));
    result.success = errors == 0;
    return result;
  }
};
} // namespace
Value libraryNames() { return field(catalog(),"imports"); }
Value documentation(const std::string &name) {
  const auto dot = name.find('.');
  const auto root = name.substr(0,dot);
  auto node = field(field(catalog(),"roots"),root);
  if (node.tipo == ValueType::NULL_VALUE) node = field(field(catalog(),"types"),root);
  if (dot == std::string::npos && node.tipo == ValueType::NULL_VALUE)
    node = field(field(catalog(),"builtins"),name);
  for (auto pos = dot; pos != std::string::npos;) {
    const auto next = name.find('.',pos + 1);
    const auto part = name.substr(pos+1,next == std::string::npos ? next : next-pos-1);
    auto child = field(field(node,"children"),part);
    if (child.tipo == ValueType::NULL_VALUE && pos == dot && root == "audio")
      child = field(field(field(field(catalog(),"types"),"WavAudio"),"children"),part);
    node = child;
    pos = next;
  }
  if (node.tipo == ValueType::NULL_VALUE) throw std::runtime_error("Simbolo desconhecido: " + name);
  return node;
}
std::vector<fs::path> sourceFiles(const fs::path &input) {
  auto path = fs::weakly_canonical(fs::absolute(input));
  if (fs::is_regular_file(path)) {
    if (path.extension() != ".jls")
      throw std::runtime_error("Inspector: esperado arquivo .jls.");
    return {path};
  }
  if (!fs::is_directory(path))
    throw std::runtime_error("Inspector: caminho nao encontrado: " +
                             path.u8string());
  std::vector<fs::path> out;
  fs::recursive_directory_iterator end;
  for (fs::recursive_directory_iterator it(path); it != end; ++it) {
    auto name = it->path().filename().u8string();
    if (it->is_directory() &&
        (name == ".git" || name == "node_modules" || name == "build" ||
         name == "dist" || name == "artifacts" || name == ".jls" ||
         name == ".jls-cache" || name == "third_party"))
      it.disable_recursion_pending();
    else if (it->is_regular_file() && it->path().extension() == ".jls")
      out.push_back(it->path());
    if (out.size() > 256)
      throw std::runtime_error(
          "Inspector: mais de 256 arquivos; escolha um projeto menor.");
  }
  std::sort(out.begin(), out.end());
  return out;
}
Result inspect(const fs::path &entry, const Options &options) {
  return Analyzer(options).run(sourceFiles(entry));
}
Result inspectSource(const std::string &source, const std::string &name,
                     const Options &options) {
  return Analyzer(options).run({fs::u8path(name)}, &source);
}
Value tokens(const std::string &source, const std::string &name) {
  auto out = std::make_shared<List>();
  Lexer lexer(source);
  for (auto &t : lexer.analisar())
    out->adicionar(tokenValue(t, name));
  return Value::fromOwnedLista(std::move(out));
}
} // namespace jls::inspection

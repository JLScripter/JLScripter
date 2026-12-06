#include "tooling/language/inspector_ast.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include <stdexcept>

namespace jls::inspection {
std::string nodeKind(NodeType type) {
  static const char *names[] = {
      "NUMBER",      "DURATION",       "STYLE_LENGTH", "COLOR",
      "STRING",      "BOOLEAN",        "NULL",         "LIST",
      "OBJECT",      "MEMBER",         "INDEX",        "METHOD_CALL",
      "IDENTIFIER",  "VARIABLE",       "BINARY",       "UNARY",
      "CALL",        "NAMED_ARGUMENT", "FUNCTION",     "FUNCTION_EXPRESSION",
      "RETURN",      "IMPORT",         "IMPORT_LIST",  "BLOCK",
      "IF",          "WHILE",          "FOR",          "CASE",
      "SWITCH",      "BREAK",          "CONTINUE",     "UI_ELEMENT",
      "TRY",         "AWAIT",          "THROW",        "STYLE_SHEET",
      "STYLE_BLOCK", "STYLE_PROPERTY", "PIPELINE",     "EXTRACT"};
  const auto n = static_cast<std::size_t>(type);
  if (n >= sizeof(names) / sizeof(*names))
    throw std::logic_error("Unknown AST node");
  return names[n];
}
std::vector<ASTNode *> children(ASTNode *n) {
  if (!n)
    return {};
  std::vector<ASTNode *> out;
  const auto add = [&](ASTNode *v) {
    if (v)
      out.push_back(v);
  };
  switch (n->tipo) {
  case NodeType::DURATION:
    add(static_cast<DurationNode *>(n)->quantidade);
    break;
  case NodeType::STYLE_LENGTH:
    add(static_cast<StyleLengthNode *>(n)->quantidade);
    break;
  case NodeType::VARIABLE:
    add(static_cast<VariableNode *>(n)->valor);
    break;
  case NodeType::NAMED_ARGUMENT:
    add(static_cast<NamedArgumentNode *>(n)->valor);
    break;
  case NodeType::MEMBER:
    add(static_cast<MemberNode *>(n)->objeto);
    break;
  case NodeType::INDEX: {
    auto p = static_cast<IndexNode *>(n);
    add(p->objeto);
    add(p->indice);
    break;
  }
  case NodeType::BINARY: {
    auto p = static_cast<BinaryNode *>(n);
    add(p->esquerda);
    add(p->direita);
    break;
  }
  case NodeType::UNARY:
    add(static_cast<UnaryNode *>(n)->expressao);
    break;
  case NodeType::LIST:
    out = static_cast<ListNode *>(n)->elementos;
    break;
  case NodeType::OBJECT:
    for (auto &p : static_cast<ObjectNode *>(n)->propriedades)
      add(p.second);
    break;
  case NodeType::CALL: {
    auto p = static_cast<CallNode *>(n);
    out = p->argumentos;
    for (auto v : p->argumentosNomeados)
      add(v->valor);
    break;
  }
  case NodeType::METHOD_CALL: {
    auto p = static_cast<MethodCallNode *>(n);
    add(p->objeto);
    for (auto v : p->argumentos)
      add(v);
    for (auto v : p->argumentosNomeados)
      add(v->valor);
    break;
  }
  case NodeType::FUNCTION: {
    auto p = static_cast<FunctionNode *>(n);
    for (auto v : p->valoresPadrao)
      add(v);
    add(p->corpo);
    break;
  }
  case NodeType::FUNCTION_EXPRESSION: {
    auto p = static_cast<FunctionExpressionNode *>(n);
    for (auto v : p->valoresPadrao)
      add(v);
    add(p->corpo);
    break;
  }
  case NodeType::RETURN:
    add(static_cast<ReturnNode *>(n)->valor);
    break;
  case NodeType::BLOCK:
    out = static_cast<BlockNode *>(n)->comandos;
    break;
  case NodeType::IMPORT_LIST:
    for (auto p : static_cast<ImportListNode *>(n)->imports)
      add(p);
    break;
  case NodeType::IF: {
    auto p = static_cast<IfNode *>(n);
    add(p->condicao);
    add(p->verdadeiro);
    add(p->falso);
    break;
  }
  case NodeType::WHILE: {
    auto p = static_cast<WhileNode *>(n);
    add(p->condicao);
    add(p->corpo);
    break;
  }
  case NodeType::FOR: {
    auto p = static_cast<ForNode *>(n);
    add(p->inicializador);
    add(p->condicao);
    add(p->incremento);
    add(p->corpo);
    break;
  }
  case NodeType::CASE: {
    auto p = static_cast<CaseNode *>(n);
    out = p->valores;
    add(p->corpo);
    break;
  }
  case NodeType::SWITCH: {
    auto p = static_cast<SwitchNode *>(n);
    add(p->expressao);
    for (auto c : p->casos)
      add(c);
    break;
  }
  case NodeType::UI_ELEMENT: {
    auto p = static_cast<UIElementNode *>(n);
    add(p->value);
    for (auto &a : p->attributes)
      add(a.value);
    for (auto c : p->children)
      add(c);
    break;
  }
  case NodeType::TRY: {
    auto p = static_cast<TryNode *>(n);
    add(p->body);
    add(p->handler);
    add(p->finalizer);
    break;
  }
  case NodeType::AWAIT:
    add(static_cast<AwaitNode *>(n)->value);
    break;
  case NodeType::THROW:
    add(static_cast<ThrowNode *>(n)->value);
    break;
  case NodeType::STYLE_SHEET:
    for (auto &r : static_cast<StyleSheetNode *>(n)->rules)
      add(r.declarations);
    break;
  case NodeType::STYLE_BLOCK:
    out = static_cast<StyleBlockNode *>(n)->statements;
    break;
  case NodeType::STYLE_PROPERTY:
    add(static_cast<StylePropertyNode *>(n)->value);
    break;
  case NodeType::PIPELINE: {
    auto p = static_cast<PipelineNode *>(n);
    add(p->input);
    for (auto &s : p->stages)
      add(s.target);
    break;
  }
  case NodeType::EXTRACT:
    add(static_cast<ExtractNode *>(n)->source);
    break;
  default:
    break;
  }
  return out;
}
Value astValue(ASTNode *n, unsigned depth) {
  if (!n)
    return Value::null();
  if (depth > 256)
    throw std::runtime_error("Inspector AST depth limit");
  auto out = std::make_shared<Object>();
  out->definir("kind", Value::fromString(nodeKind(n->tipo)));
  std::string name;
  switch (n->tipo) {
  case NodeType::IDENTIFIER:
    name = static_cast<IdentifierNode *>(n)->nome;
    break;
  case NodeType::VARIABLE:
    name = static_cast<VariableNode *>(n)->nome;
    break;
  case NodeType::FUNCTION:
    name = static_cast<FunctionNode *>(n)->nome;
    break;
  case NodeType::CALL:
    name = static_cast<CallNode *>(n)->nome;
    break;
  case NodeType::METHOD_CALL:
    name = static_cast<MethodCallNode *>(n)->metodo;
    break;
  case NodeType::MEMBER:
    name = static_cast<MemberNode *>(n)->nome;
    break;
  case NodeType::IMPORT:
    name = static_cast<ImportNode *>(n)->pacote;
    out->definir("alias",
                 Value::fromString(static_cast<ImportNode *>(n)->apelido));
    break;
  case NodeType::BINARY:
    name = static_cast<BinaryNode *>(n)->operador;
    break;
  case NodeType::UNARY:
    name = static_cast<UnaryNode *>(n)->operador;
    break;
  case NodeType::STRING:
    out->definir("value",
                 Value::fromString(static_cast<StringNode *>(n)->valor));
    break;
  case NodeType::NUMBER:
    out->definir("value",
                 Value::fromNumber(static_cast<NumberNode *>(n)->valor));
    break;
  default:
    break;
  }
  if (!name.empty())
    out->definir("name", Value::fromString(name));
  auto list = std::make_shared<List>();
  for (auto c : children(n))
    list->adicionar(astValue(c, depth + 1));
  out->definir("children", Value::fromOwnedLista(std::move(list)));
  return Value::fromOwnedObject(std::move(out));
}
Value tokenValue(const Token &t, const std::string &file) {
  auto o = std::make_shared<Object>();
  o->definir("type", Value::fromString(nomeToken(t.tipo)));
  o->definir("value", Value::fromString(t.lexema));
  o->definir("file", Value::fromString(file));
  o->definir("line", Value::fromNumber(t.linhaInicio));
  o->definir("column", Value::fromNumber(t.colunaInicio));
  o->definir("start", Value::fromNumber(t.inicio));
  o->definir("end", Value::fromNumber(t.fim));
  return Value::fromOwnedObject(std::move(o));
}
} // namespace jls::inspection

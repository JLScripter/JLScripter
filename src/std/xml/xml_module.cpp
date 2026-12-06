#include "std/xml/xml_module.hpp"
#include "runtime/core/module.hpp"
#include "runtime/files/file_service.hpp"
#include "runtime/text/utf8.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <regex>
#include <set>

namespace {
using Files = jls::files::FileService;
struct Options {
  bool ordered = false;
  std::size_t depth = 128, nodes = 100000;
};
[[noreturn]] void problem(const std::string &message,
                          const std::string &source = "", std::size_t at = 0,
                          const std::string &file = "<xml>") {
  JLRuntimeError error(
      JLErrorCode::SYNTAX, "XmlError: " + message, "xml", {}, {}, {}, {},
      "Confira as tags e atributos; para conteudo misto use preserveOrder: "
      "true. DTD/entidades externas nao sao permitidos.");
  error.sourceFile = file;
  error.sourceLine = 1;
  error.sourceColumn = 1;
  for (std::size_t i = 0; i < std::min(at, source.size()); ++i) {
    if (source[i] == '\n') {
      ++error.sourceLine;
      error.sourceColumn = 1;
    } else if ((static_cast<unsigned char>(source[i]) & 0xc0) != 0x80)
      ++error.sourceColumn;
  }
  throw error;
}
Options options(const Value &value) {
  FunctionSpec spec;
  spec.name = "xml.options";
  ParameterSpec ordered("preserveOrder", {ValueType::BOOLEAN});
  ordered.aliases = {"preservarOrdem"};
  ordered.optional(Value::fromBoolean(false));
  ParameterSpec depth("maxDepth", {ValueType::NUMBER});
  depth.aliases = {"profundidadeMaxima"};
  depth.optional(Value::fromNumber(128));
  depth.minimum = 1;
  depth.maximum = 128;
  ParameterSpec nodes("maxNodes", {ValueType::NUMBER});
  nodes.aliases = {"maximoNos"};
  nodes.optional(Value::fromNumber(100000));
  nodes.minimum = 1;
  nodes.maximum = 1000000;
  spec.parameters = {ordered, depth, nodes};
  CallArguments args;
  if (value.tipo != ValueType::NULL_VALUE) {
    if (value.tipo != ValueType::OBJECT || !value.objeto)
      problem("opcoes devem ser objeto.");
    for (const auto &item : value.objeto->itens())
      args.named.emplace(item);
  }
  const auto values = spec.bind(args);
  Options result;
  result.ordered = values[0].booleano;
  for (std::size_t i = 1; i < 3; ++i)
    if (!std::isfinite(values[i].numero) ||
        std::floor(values[i].numero) != values[i].numero)
      problem("limites devem ser inteiros finitos.");
  result.depth = static_cast<std::size_t>(values[1].numero);
  result.nodes = static_cast<std::size_t>(values[2].numero);
  return result;
}
bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
std::string trim(const std::string &s) {
  auto a = s.find_first_not_of(" \t\r\n");
  return a == std::string::npos
             ? ""
             : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
bool xmlChar(char32_t c) {
  return c == 9 || c == 10 || c == 13 || (c >= 32 && c <= 0xd7ff) ||
         (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff);
}
bool startChar(char32_t c) {
  return c == ':' || c == '_' || (c >= 'A' && c <= 'Z') ||
         (c >= 'a' && c <= 'z') || (c >= 0xc0 && c <= 0xd6) ||
         (c >= 0xd8 && c <= 0xf6) || (c >= 0xf8 && c <= 0x2ff) ||
         (c >= 0x370 && c <= 0x37d) || (c >= 0x37f && c <= 0x1fff) ||
         (c >= 0x200c && c <= 0x200d) || (c >= 0x2070 && c <= 0x218f) ||
         (c >= 0x2c00 && c <= 0x2fef) || (c >= 0x3001 && c <= 0xd7ff) ||
         (c >= 0xf900 && c <= 0xfdcf) || (c >= 0xfdf0 && c <= 0xfffd) ||
         (c >= 0x10000 && c <= 0xeffff);
}
bool nameChar(char32_t c) {
  return startChar(c) || c == '-' || c == '.' || (c >= '0' && c <= '9') ||
         c == 0xb7 || (c >= 0x300 && c <= 0x36f) ||
         (c >= 0x203f && c <= 0x2040);
}
bool validName(const std::string &text) {
  std::size_t i = 0;
  char32_t c;
  if (!jls::utf8::next(text, i, c) || !startChar(c))
    return false;
  while (i < text.size())
    if (!jls::utf8::next(text, i, c) || !nameChar(c))
      return false;
  return true;
}
void appendScalar(std::string &out, char32_t c) {
  if (c < 128)
    out += static_cast<char>(c);
  else if (c < 2048) {
    out += static_cast<char>(0xc0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 63));
  } else if (c < 65536) {
    out += static_cast<char>(0xe0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 63));
    out += static_cast<char>(0x80 | (c & 63));
  } else {
    out += static_cast<char>(0xf0 | (c >> 18));
    out += static_cast<char>(0x80 | ((c >> 12) & 63));
    out += static_cast<char>(0x80 | ((c >> 6) & 63));
    out += static_cast<char>(0x80 | (c & 63));
  }
}
void validateText(const std::string &text) {
  if (text.size() > Files::readLimit())
    problem("entrada/saida excede limite de texto.");
  char32_t c;
  for (std::size_t i = 0; i < text.size();)
    if (!jls::utf8::next(text, i, c) || !xmlChar(c))
      problem("sequencia UTF-8 ou caractere XML 1.0 invalido.", text, i);
}
enum class Kind { Element, Text, Cdata, Comment, Instruction, Declaration };
struct Node {
  Kind kind = Kind::Element;
  std::string name, text;
  std::vector<std::pair<std::string, std::string>> attrs;
  std::vector<Node> children;
};
class Parser {
  std::string source, file;
  Options settings;
  std::size_t pos = 0, count = 0;
  bool starts(const std::string &text) const {
    return source.compare(pos, text.size(), text) == 0;
  }
  [[noreturn]] void fail(const std::string &message) const {
    problem(message, source, pos, file);
  }
  void add() {
    if (++count > settings.nodes)
      fail("quantidade maxima de nos excedida.");
  }
  void spaces() {
    while (pos < source.size() && space(source[pos]))
      ++pos;
  }
  void expect(char c) {
    if (pos >= source.size() || source[pos] != c)
      fail(std::string("esperado '") + c + "'.");
    ++pos;
  }
  std::string name() {
    const auto start = pos;
    auto next = pos;
    char32_t c;
    if (!jls::utf8::next(source, next, c) || !startChar(c))
      fail("nome XML invalido.");
    pos = next;
    while (pos < source.size()) {
      next = pos;
      if (!jls::utf8::next(source, next, c) || !nameChar(c))
        break;
      pos = next;
    }
    return source.substr(start, pos - start);
  }
  std::string entities(const std::string &text, bool attribute) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
      char c = text[i];
      if (c != '&') {
        out += attribute && space(c) ? ' ' : c;
        continue;
      }
      const auto end = text.find(';', i + 1);
      if (end == std::string::npos || end - i > 32)
        fail("entidade XML invalida ou sem ponto e virgula.");
      const auto entity = text.substr(i + 1, end - i - 1);
      if (entity == "amp")
        out += '&';
      else if (entity == "lt")
        out += '<';
      else if (entity == "gt")
        out += '>';
      else if (entity == "quot")
        out += '"';
      else if (entity == "apos")
        out += '\'';
      else if (!entity.empty() && entity[0] == '#') {
        const bool hex = entity.size() > 1 && entity[1] == 'x';
        const auto offset = hex ? 2U : 1U;
        unsigned scalar = 0;
        const auto parsed = std::from_chars(entity.data() + offset,
                                            entity.data() + entity.size(),
                                            scalar, hex ? 16 : 10);
        if (parsed.ec != std::errc{} ||
            parsed.ptr != entity.data() + entity.size() ||
            !xmlChar(static_cast<char32_t>(scalar)))
          fail("entidade numerica XML invalida.");
        appendScalar(out, static_cast<char32_t>(scalar));
      } else
        fail("entidade XML desconhecida; DTD/entidade externa bloqueada.");
      i = end;
    }
    return out;
  }
  std::string attribute() {
    if (pos >= source.size() || (source[pos] != '\'' && source[pos] != '"'))
      fail("atributo exige aspas.");
    const char quote = source[pos++];
    const auto start = pos;
    const auto end = source.find(quote, pos);
    if (end == std::string::npos)
      fail("atributo sem fechamento.");
    if (source.find('<', pos) < end)
      fail("< literal em atributo.");
    const auto result = entities(source.substr(start, end - start), true);
    pos = end + 1;
    return result;
  }
  Node special() {
    add();
    Node node;
    if (starts("<!--")) {
      node.kind = Kind::Comment;
      pos += 4;
      const auto end = source.find("-->", pos);
      if (end == std::string::npos)
        fail("comentario sem fechamento.");
      node.text = source.substr(pos, end - pos);
      if (node.text.find("--") != std::string::npos ||
          (!node.text.empty() && node.text.back() == '-'))
        fail("comentario XML invalido.");
      pos = end + 3;
      return node;
    }
    if (starts("<![CDATA[")) {
      node.kind = Kind::Cdata;
      pos += 9;
      const auto end = source.find("]]>", pos);
      if (end == std::string::npos)
        fail("CDATA sem fechamento.");
      node.text = source.substr(pos, end - pos);
      pos = end + 3;
      return node;
    }
    if (starts("<?")) {
      const auto begin = pos;
      pos += 2;
      node.kind = Kind::Instruction;
      node.name = name();
      const auto end = source.find("?>", pos);
      if (end == std::string::npos)
        fail("instrucao sem fechamento.");
      if (pos != end && !space(source[pos]))
        fail("instrucao XML exige separador.");
      const auto original = source.substr(pos, end - pos);
      spaces();
      node.text = source.substr(pos, end - pos);
      pos = end + 2;
      auto lower = node.name;
      for (auto &c : lower)
        if (c >= 'A' && c <= 'Z')
          c = static_cast<char>(c - 'A' + 'a');
      if (lower == "xml") {
        if (node.name != "xml" || begin != 0)
          fail("declaracao XML deve estar no inicio do documento.");
        static const std::regex declaration(
            R"DECL(^\s+version\s*=\s*(?:"1\.0"|'1\.0')(?:\s+encoding\s*=\s*(?:"(?:UTF-8|utf-8|UTF-16|utf-16)"|'(?:UTF-8|utf-8|UTF-16|utf-16)'))?(?:\s+standalone\s*=\s*(?:"(?:yes|no)"|'(?:yes|no)'))?\s*$)DECL");
        if (original.size() > 256 || !std::regex_match(original, declaration))
          fail("declaracao XML 1.0 invalida ou codificacao nao suportada.");
        node.kind = Kind::Declaration;
        node.text = original;
      }
      return node;
    }
    fail("DTD/entidade externa bloqueada por seguranca.");
  }
  Node element(std::size_t depth) {
    if (depth > settings.depth)
      fail("profundidade XML excede limite seguro de 128 niveis ou maxDepth.");
    add();
    Node node;
    expect('<');
    node.name = name();
    std::set<std::string> seen;
    for (;;) {
      const auto before = pos;
      spaces();
      if (starts("/>") || starts(">"))
        break;
      if (pos == before)
        fail("atributos precisam ser separados por espaco.");
      const auto key = name();
      if (!seen.insert(key).second)
        fail("atributo duplicado.");
      add();
      spaces();
      expect('=');
      spaces();
      node.attrs.emplace_back(key, attribute());
    }
    if (starts("/>")) {
      pos += 2;
      return node;
    }
    expect('>');
    while (pos < source.size()) {
      if (starts("</")) {
        pos += 2;
        const auto close = name();
        spaces();
        expect('>');
        if (close != node.name)
          fail("tag de fechamento nao corresponde a <" + node.name + ">.");
        return node;
      }
      if (starts("<!") || starts("<?")) {
        node.children.push_back(special());
        continue;
      }
      if (starts("<")) {
        node.children.push_back(element(depth + 1));
        continue;
      }
      add();
      Node text;
      text.kind = Kind::Text;
      const auto next = source.find('<', pos);
      const auto end = next == std::string::npos ? source.size() : next;
      const auto raw = source.substr(pos, end - pos);
      if (raw.find("]]>") != std::string::npos)
        fail("]]> literal fora de CDATA.");
      text.text = entities(raw, false);
      pos = end;
      node.children.push_back(std::move(text));
    }
    fail("elemento <" + node.name + "> sem fechamento.");
  }

public:
  Parser(const std::string &input, const Options &opts, std::string path)
      : file(std::move(path)), settings(opts) {
    if (input.size() > Files::readLimit())
      problem("entrada excede limite de texto.", input, 0, file);
    char32_t c;
    for (std::size_t i = 0; i < input.size();)
      if (!jls::utf8::next(input, i, c) || !xmlChar(c))
        problem("sequencia UTF-8 ou caractere XML 1.0 invalido.", input, i,
                file);
    std::size_t start = input.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;
    for (std::size_t i = start; i < input.size(); ++i) {
      if (input[i] == '\r') {
        source += '\n';
        if (i + 1 < input.size() && input[i + 1] == '\n')
          ++i;
      } else
        source += input[i];
    }
  }
  std::vector<Node> parse() {
    std::vector<Node> nodes;
    bool root = false;
    while (pos < source.size()) {
      if (starts("<!--") || starts("<?")) {
        nodes.push_back(special());
        continue;
      }
      if (starts("<!"))
        fail("DTD/entidade externa bloqueada por seguranca.");
      if (starts("<")) {
        if (root)
          fail("mais de um elemento raiz.");
        nodes.push_back(element(1));
        root = true;
        continue;
      }
      const auto start = pos;
      spaces();
      if (pos == start)
        fail("texto fora do elemento raiz.");
      add();
      Node node;
      node.kind = Kind::Text;
      node.text = source.substr(start, pos - start);
      nodes.push_back(std::move(node));
    }
    if (!root)
      fail("documento nao possui elemento raiz.");
    return nodes;
  }
};
Value ordered(const Node &node) {
  auto object = std::make_shared<Object>();
  if (node.kind == Kind::Element) {
    object->definir("#nome", Value::fromString(node.name));
    auto attrs = std::make_shared<Object>();
    for (const auto &attr : node.attrs)
      attrs->definir(attr.first, Value::fromString(attr.second));
    object->definir("@atributos", Value::fromOwnedObject(attrs));
    auto children = std::make_shared<List>();
    for (const auto &child : node.children)
      children->adicionar(ordered(child));
    object->definir("#conteudo", Value::fromOwnedLista(children));
  } else if (node.kind == Kind::Instruction) {
    auto pi = std::make_shared<Object>();
    pi->definir("alvo", Value::fromString(node.name));
    pi->definir("texto", Value::fromString(node.text));
    object->definir("#instrucao", Value::fromOwnedObject(pi));
  } else
    object->definir(node.kind == Kind::Text      ? "#texto"
                    : node.kind == Kind::Cdata   ? "#cdata"
                    : node.kind == Kind::Comment ? "#comentario"
                                                 : "#declaracao",
                    Value::fromString(node.text));
  return Value::fromOwnedObject(object);
}
Value legacy(const Node &node, bool &mixed, bool preserveSpace = false) {
  for (const auto &attr : node.attrs)
    if (attr.first == "xml:space")
      preserveSpace = attr.second == "preserve";
  auto result = std::make_shared<Object>();
  if (!node.attrs.empty()) {
    auto attrs = std::make_shared<Object>();
    for (const auto &item : node.attrs)
      attrs->definir(item.first, Value::fromString(item.second));
    result->definir("@atributos", Value::fromOwnedObject(attrs));
  }
  bool elements = false;
  std::string text;
  for (const auto &child : node.children) {
    if (child.kind == Kind::Text || child.kind == Kind::Cdata)
      text += child.text;
    if (child.kind != Kind::Element)
      continue;
    elements = true;
    auto value = legacy(child, mixed, preserveSpace);
    if (!result->existe(child.name))
      result->definir(child.name, value);
    else {
      auto current = result->obter(child.name);
      if (current.tipo != ValueType::LISTA) {
        auto list = std::make_shared<List>();
        list->adicionar(current);
        current = Value::fromOwnedLista(list);
        result->atribuir(child.name, current);
      }
      current.lista->adicionar(value);
    }
  }
  if (elements && !trim(text).empty())
    mixed = true;
  if (!preserveSpace)
    text = trim(text);
  if (!elements && node.attrs.empty())
    return Value::fromString(text);
  if (!text.empty())
    result->definir("#texto", Value::fromString(text));
  return Value::fromOwnedObject(result);
}
Value parse(const std::string &text, const Options &settings,
            const std::string &file) {
  const auto nodes = Parser(text, settings, file).parse();
  auto result = std::make_shared<Object>();
  if (settings.ordered) {
    auto list = std::make_shared<List>();
    for (const auto &node : nodes)
      list->adicionar(ordered(node));
    result->definir("#documento", Value::fromOwnedLista(list));
  } else {
    bool mixed = false;
    for (const auto &node : nodes)
      if (node.kind == Kind::Element)
        result->definir(node.name, legacy(node, mixed));
    if (mixed)
      std::cerr << "XmlMixedContentWarning: modo compacto agrupa texto misto; "
                   "use preserveOrder: true para preservar a ordem.\n";
  }
  return Value::fromOwnedObject(result);
}
class Writer {
  Options settings;
  std::string output;
  std::size_t count = 0;
  std::set<const void *> active;
  void add(const std::string &text) {
    if (text.size() > Files::readLimit() - output.size())
      problem("saida XML excede limite de texto.");
    output += text;
  }
  void tick(std::size_t depth) {
    if (depth > settings.depth || ++count > settings.nodes)
      problem("maxDepth/maxNodes excedido na serializacao.");
  }
  struct Guard {
    std::set<const void *> &active;
    const void *id;
    Guard(std::set<const void *> &a, const void *p) : active(a), id(p) {
      if (!p || !active.insert(p).second)
        problem("ciclo ou objeto invalido na serializacao XML.");
    }
    ~Guard() { active.erase(id); }
  };
  std::string scalar(const Value &value) {
    if (value.tipo == ValueType::NULL_VALUE)
      return "";
    if (value.tipo != ValueType::STRING && value.tipo != ValueType::NUMBER &&
        value.tipo != ValueType::BOOLEAN)
      problem("texto/atributo XML exige valor escalar.");
    if (value.tipo == ValueType::NUMBER && !std::isfinite(value.numero))
      problem("numero nao finito no XML.");
    const auto text = value.toString();
    validateText(text);
    return text;
  }
  void escaped(const std::string &text, bool attr = false) {
    validateText(text);
    for (char c : text) {
      switch (c) {
      case '&':
        add("&amp;");
        break;
      case '<':
        add("&lt;");
        break;
      case '>':
        add("&gt;");
        break;
      case '"':
        add(attr ? "&quot;" : "\"");
        break;
      case '\r':
        add("&#13;");
        break;
      case '\n':
        add(attr ? "&#10;" : "\n");
        break;
      case '\t':
        add(attr ? "&#9;" : "\t");
        break;
      default:
        add(std::string(1, c));
      }
    }
  }
  void attributes(const Value &value, std::size_t depth) {
    if (value.tipo != ValueType::OBJECT || !value.objeto)
      problem("@atributos exige objeto.");
    Guard guard(active, value.objeto);
    for (const auto &name : value.objeto->ordem()) {
      tick(depth);
      if (!validName(name))
        problem("nome de atributo XML invalido.");
      add(" " + name + "=\"");
      escaped(scalar(value.objeto->obter(name)), true);
      add("\"");
    }
  }
  void element(const std::string &name, const Value &value, std::size_t depth) {
    tick(depth);
    if (!validName(name))
      problem("nome de elemento XML invalido.");
    if (value.tipo == ValueType::LISTA) {
      Guard guard(active, value.lista);
      for (const auto &item : value.lista->valores)
        element(name, item, depth + 1);
      return;
    }
    add("<" + name);
    if (value.tipo == ValueType::OBJECT) {
      Guard guard(active, value.objeto);
      if (value.objeto->existe("@atributos"))
        attributes(value.objeto->obter("@atributos"), depth);
      add(">");
      if (value.objeto->existe("#texto"))
        escaped(scalar(value.objeto->obter("#texto")));
      for (const auto &child : value.objeto->ordem())
        if (child != "@atributos" && child != "#texto")
          element(child, value.objeto->obter(child), depth + 1);
    } else {
      add(">");
      escaped(scalar(value));
    }
    add("</" + name + ">");
  }
  void orderedNode(const Value &value, std::size_t depth) {
    if (value.tipo != ValueType::OBJECT || !value.objeto)
      problem("no ordenado deve ser objeto.");
    tick(value.objeto->existe("#nome") ? depth : depth - 1);
    Guard guard(active, value.objeto);
    const auto object = value.objeto;
    if (object->existe("#nome")) {
      if (object->tamanho() != 3 || !object->existe("@atributos") ||
          !object->existe("#conteudo"))
        problem("estrutura de elemento ordenado invalida.");
      const auto name = scalar(object->obter("#nome"));
      if (!validName(name))
        problem("nome XML invalido.");
      add("<" + name);
      attributes(object->obter("@atributos"), depth);
      add(">");
      const auto list = object->obter("#conteudo");
      if (list.tipo != ValueType::LISTA || !list.lista)
        problem("#conteudo exige lista.");
      Guard children(active, list.lista);
      for (const auto &child : list.lista->valores)
        orderedNode(child, depth + 1);
      add("</" + name + ">");
      return;
    }
    if (object->tamanho() != 1)
      problem("no ordenado invalido.");
    const auto &kind = object->ordem().front();
    const auto data = object->obter(kind);
    if (kind == "#texto")
      escaped(scalar(data));
    else if (kind == "#cdata") {
      const auto text = scalar(data);
      if (text.find("]]>") != std::string::npos)
        problem("CDATA contem fechamento literal.");
      add("<![CDATA[" + text + "]]>");
    } else if (kind == "#comentario") {
      const auto text = scalar(data);
      if (text.find("--") != std::string::npos ||
          (!text.empty() && text.back() == '-'))
        problem("comentario invalido.");
      add("<!--" + text + "-->");
    } else if (kind == "#declaracao")
      add("<?xml" + scalar(data) + "?>");
    else if (kind == "#instrucao") {
      if (data.tipo != ValueType::OBJECT || !data.objeto ||
          data.objeto->tamanho() != 2 || !data.objeto->existe("alvo") ||
          !data.objeto->existe("texto"))
        problem("instrucao invalida.");
      const auto name = scalar(data.objeto->obter("alvo")),
                 text = scalar(data.objeto->obter("texto"));
      if (!validName(name) || text.find("?>") != std::string::npos)
        problem("instrucao invalida.");
      add("<?" + name + (text.empty() ? "" : " ") + text + "?>");
    } else
      problem("tipo de no ordenado desconhecido.");
  }

public:
  explicit Writer(Options opts) : settings(opts) {}
  std::string write(const Value &value) {
    if (value.tipo != ValueType::OBJECT || !value.objeto ||
        value.objeto->tamanho() != 1)
      problem("criar exige objeto com exatamente uma raiz ou #documento.");
    Guard guard(active, value.objeto);
    if (settings.ordered) {
      if (!value.objeto->existe("#documento"))
        problem("preserveOrder exige #documento.");
      const auto list = value.objeto->obter("#documento");
      if (list.tipo != ValueType::LISTA || !list.lista)
        problem("#documento exige lista.");
      Guard items(active, list.lista);
      for (const auto &node : list.lista->valores)
        orderedNode(node, 1);
    } else {
      const auto &name = value.objeto->ordem().front();
      element(name, value.objeto->obter(name), 1);
      add("\n");
    }
    // Validate document constraints too (single root, declarations, forbidden
    // constructs).
    Parser(output, settings, "<xml.create>").parse();
    return output;
  }
};
Value option(const std::vector<Value> &a, std::size_t i) {
  return a.size() > i ? a[i] : Value{};
}
} // namespace
Module *XmlModule::criar() {
  auto *xml = new Module("xml");
  xml->definirNativo("parse", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 2, "xml.parse");
    return parse(ModuleUtils::texto(a, 0, "xml.parse"), options(option(a, 1)),
                 "<xml.parse>");
  });
  xml->definirNativo("ler", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 2, "xml.ler");
    const auto file = ModuleUtils::texto(a, 0, "xml.ler");
    return parse(Files::local().readText(file), options(option(a, 1)), file);
  });
  xml->definirNativo("criar", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 2, "xml.criar");
    return Value::fromString(Writer(options(option(a, 1))).write(a[0]));
  });
  xml->definirNativo("salvar", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 3, "xml.salvar");
    const auto file = ModuleUtils::texto(a, 0, "xml.salvar");
    const auto settings = options(option(a, 2));
    const auto text = a[1].tipo == ValueType::STRING
                          ? a[1].texto
                          : Writer(settings).write(a[1]);
    Parser(text, settings, file).parse();
    Files::local().atomicWrite(file, text);
    return Value::fromBoolean(true);
  });
  xml->definirAliasNativo("read", "ler");
  xml->definirAliasNativo("create", "criar");
  xml->definirAliasNativo("save", "salvar");
  return xml;
}

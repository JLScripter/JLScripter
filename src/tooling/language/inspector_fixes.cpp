#include "frontend/lexer/lexer.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "tooling/language/inspector.hpp"
#include "tooling/package/package_metadata.hpp"
#include <algorithm>

namespace jls::inspection {
namespace {
struct Edit {
  std::size_t start, end;
  std::string replacement, code;
};
std::vector<Edit> plan(const std::string &source) {
  Lexer lexer(source);
  const auto tokens = lexer.analisar();
  const std::size_t bom = source.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;
  std::vector<Edit> edits;
  // Only exact import tokens, never substitutions in comments or strings.
  for (std::size_t i = 0; i + 2 < tokens.size(); ++i)
    if (tokens[i].tipo == TokenType::IMPORT &&
        tokens[i + 1].tipo == TokenType::HASH && tokens[i + 2].lexema == "htpp")
      edits.push_back({tokens[i + 2].inicio + bom, tokens[i + 2].fim + bom,
                       "http", "JL002"});
  std::size_t start = 0;
  while (start < source.size()) {
    auto end = source.find('\n', start);
    if (end == std::string::npos)
      end = source.size();
    auto physicalEnd = end;
    if (physicalEnd > start && source[physicalEnd - 1] == '\r')
      --physicalEnd;
    auto trim = physicalEnd;
    while (trim > start &&
           (source[trim - 1] == ' ' || source[trim - 1] == '\t'))
      --trim;
    bool protectedText = false;
    for (auto &t : tokens)
      if (t.tipo == TokenType::STRING && trim < t.fim + bom &&
          physicalEnd > t.inicio + bom)
        protectedText = true;
    if (trim < physicalEnd && !protectedText)
      edits.push_back({trim, physicalEnd, "", "JL-FIX-WHITESPACE"});
    start = end + 1;
  }
  std::sort(edits.begin(), edits.end(),
            [](auto &a, auto &b) { return a.start < b.start; });
  return edits;
}
} // namespace
Value fixes(const std::filesystem::path &entry, bool apply) {
  auto proposals = std::make_shared<List>();
  std::size_t count = 0;
  for (auto &path : sourceFiles(entry)) {
    const auto original = packages::readText(path);
    const auto edits = plan(original);
    auto candidate = original;
    for (auto i = edits.rbegin(); i != edits.rend(); ++i)
      candidate.replace(i->start, i->end - i->start, i->replacement);
    const auto before = inspectSource(original, path.u8string()),
               after = inspectSource(candidate, path.u8string());
    const auto errors = [](const Result &r) {
      return r.report.objeto->obter("errors").numero;
    };
    if (errors(after) > errors(before))
      throw std::runtime_error(
          "FixVerificationError: proposta criaria diagnosticos adicionais.");
    for (auto &e : edits) {
      auto o = std::make_shared<Object>();
      o->definir("file", Value::fromString(path.u8string()));
      o->definir("start", Value::fromNumber(e.start));
      o->definir("end", Value::fromNumber(e.end));
      o->definir("replacement", Value::fromString(e.replacement));
      o->definir("diagnostic", Value::fromString(e.code));
      o->definir("safe", Value::fromBoolean(true));
      o->definir("applied", Value::fromBoolean(apply));
      proposals->adicionar(Value::fromOwnedObject(std::move(o)));
    }
    if (apply && !edits.empty()) {
      if (packages::readText(path) != original)
        throw std::runtime_error(
            "FixConflictError: arquivo mudou depois da proposta: " +
            path.u8string());
      packages::writeText(path, candidate);
    }
    count += edits.size();
  }
  auto o = std::make_shared<Object>();
  o->definir("mode", Value::fromString(apply ? "apply" : "dry-run"));
  o->definir("count", Value::fromNumber(count));
  o->definir("edits", Value::fromOwnedLista(std::move(proposals)));
  return Value::fromOwnedObject(std::move(o));
}
} // namespace jls::inspection

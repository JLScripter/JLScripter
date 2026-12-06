#include "application/cli/argument_parser.hpp"
#include "application/cli/jls_cli.hpp"
#include "diagnostics/jerror.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "tooling/language/inspector.hpp"
#include <iostream>
#include <stdexcept>

int JlsCli::inspectorCmd(const std::vector<std::string> &args) {
  const auto parsed = ArgumentParser::parse(
      std::vector<std::string>(args.begin() + 1, args.end()),
      {{"help", 'h', false},
       {"json", 0, false},
       {"deep", '\0', false},
       {"format", '\0', true},
       {"tokens", '\0', false},
       {"ast", '\0', false},
       {"backend", '\0', true}});
  if (!parsed.valid)
    throw std::runtime_error(parsed.error);
  const auto &command = args.front();
  if (command == "docs" || command == "libraries") {
    const bool docs = command == "docs";
    if (parsed.has("help")) { std::cout << "jls " << command << (docs ? " <simbolo>" : "") << " [--json]\n"; return 0; }
    if (parsed.positionals.size() != (docs ? 1U : 0U)) throw std::runtime_error("Uso: jls " + command + (docs ? " <simbolo>" : "") + " [--json]");
    const auto data = docs ? jls::inspection::documentation(parsed.positionals[0]) : jls::inspection::libraryNames();
    if (!docs && !parsed.has("json")) {
      for (const auto &item : data.lista->valores) std::cout << "#" << item.texto << '\n';
    } else std::cout << data.toJson() << '\n';
    return 0;
  }
  if (parsed.has("help")) {
    std::cout << "jls " << args[0]
              << " <arquivo.jls|diretorio> [--deep] [--format json] [--backend "
                 "interpreter|packaged|native] [--tokens] [--ast]\nAnalise "
                 "estatica: nao executa o programa nem seus imports.\n";
    return 0;
  }
  if (parsed.positionals.size() != 1)
    throw std::runtime_error(
        "Uso: jls " + args[0] +
        " <arquivo.jls|diretorio> [--deep] [--format json]");
  const auto format = parsed.has("format") ? parsed.value("format") : "text";
  if (format != "text" && format != "json")
    throw std::runtime_error("Formato deve ser text ou json.");
  jls::inspection::Options options;
  options.symbols = command == "symbols";
  options.deep = parsed.has("deep") || options.symbols;
  options.tokens = parsed.has("tokens");
  options.ast = parsed.has("ast");
  options.backend =
      parsed.has("backend") ? parsed.value("backend") : "interpreter";
  auto result = jls::inspection::inspect(
      std::filesystem::u8path(parsed.positionals[0]), options);
  if (parsed.has("json") || format == "json" || options.tokens || options.ast || options.symbols)
    std::cout << result.report.toJson() << '\n';
  else {
    for (auto &d : result.report.objeto->obter("diagnostics").lista->valores) {
      const auto o = d.objeto;
      std::cout << o->obter("file").texto << ":" << o->obter("line").numero
                << ":" << o->obter("column").numero << " "
                << o->obter("severity").texto << " " << o->obter("code").texto
                << ": " << o->obter("message").texto << '\n';
      for (auto &s : o->obter("suggestions").lista->valores)
        std::cout << "  Sugestao: " << s.texto << '\n';
    }
    std::cout << result.files.size() << " arquivo(s), "
              << result.report.objeto->obter("errors").numero << " erro(s), "
              << result.report.objeto->obter("warnings").numero
              << " aviso(s). Analise estatica, sem executar codigo.\n";
  }
  return result.success ? 0 : 1;
}
int JlsCli::explainCmd(const std::vector<std::string> &args) {
  if (args.size() != 2)
    throw std::runtime_error("Uso: jls explain JL013");
  for (int i = 0; i <= static_cast<int>(JLErrorCode::CALC_CONVERGENCE); ++i) {
    auto code = static_cast<JLErrorCode>(i);
    if (JLError::identificador(code) != args[1])
      continue;
    JLRuntimeError error(code, args[1]);
    auto d = JLError::analisar(error, "<explain>");
    std::cout << args[1] << "\n"
              << d.explicacao << "\nSugestao: " << d.sugestao << '\n';
    return 0;
  }
  throw std::runtime_error("Codigo de diagnostico desconhecido: " + args[1]);
}

#include "std/cli/cli_testing.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/execution/exit_status.hpp"
#include "runtime/io/standard_input.hpp"
#include "std/cli/cli_app.hpp"
#include <cmath>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

namespace {
std::recursive_mutex captureMutex;
class Buffer final : public std::streambuf {
  std::streambuf *fallback;
  std::thread::id owner = std::this_thread::get_id();

protected:
  std::streamsize xsputn(const char *s, std::streamsize n) override {
    if (std::this_thread::get_id() != owner)
      return fallback->sputn(s, n);
    const auto accepted = std::min<std::size_t>(static_cast<std::size_t>(n),
                                                1024 * 1024 - content.size());
    content.append(s, accepted);
    truncated |= accepted < static_cast<std::size_t>(n);
    return n;
  }
  int overflow(int c) override {
    if (c == traits_type::eof())
      return traits_type::not_eof(c);
    const char value = static_cast<char>(c);
    xsputn(&value, 1);
    return c;
  }
  int sync() override { return fallback->pubsync(); }

public:
  explicit Buffer(std::streambuf *fallback) : fallback(fallback) {}
  std::string content;
  bool truncated = false;
};
struct Capture {
  std::unique_lock<std::recursive_mutex> lock{captureMutex};
  std::streambuf *out = std::cout.rdbuf(), *err = std::cerr.rdbuf();
  std::ios::iostate outState = std::cout.rdstate(),
                    errState = std::cerr.rdstate();
  Buffer output{out}, error{err};
  Capture() {
    std::cout.rdbuf(&output);
    std::cerr.rdbuf(&error);
  }
  ~Capture() {
    std::cout.rdbuf(out);
    std::cerr.rdbuf(err);
    std::cout.clear(outState);
    std::cerr.clear(errState);
  }
};
} // namespace
Value CliTesting::run(CliApp &app, const Value &options) {
  const auto previousSession = *app.session;
  struct RestoreSession {
    std::shared_ptr<CliSessionState> session;
    CliSessionState value;
    ~RestoreSession() { *session = value; }
  } restoreSession{app.session, previousSession};
  if (options.tipo != ValueType::OBJECT || !options.objeto)
    throw cliArgumentError("cli.testar exige objeto de opcoes.");
  std::vector<std::string> argv;
  std::string input;
  unsigned timeout = 5000;
  for (auto &[key, value] : options.objeto->itens()) {
    if (key == "comando" || key == "command") {
      if (value.tipo != ValueType::STRING)
        throw cliArgumentError("cli.testar comando deve ser texto.");
      argv.insert(argv.begin(), value.texto);
    } else if (key == "argumentos" || key == "arguments") {
      if (value.tipo != ValueType::LISTA || !value.lista)
        throw cliArgumentError("cli.testar argumentos devem ser lista.");
      for (auto &v : value.lista->valores) {
        if (v.tipo != ValueType::STRING)
          throw cliArgumentError("cli.testar argv exige textos.");
        argv.push_back(v.texto);
      }
    } else if (key == "entrada" || key == "input") {
      if (value.tipo != ValueType::STRING)
        throw cliArgumentError("cli.testar entrada deve ser texto.");
      input = value.texto;
    } else if (key == "timeout") {
      if (value.tipo != ValueType::NUMBER || value.numero < 1 ||
          value.numero > 120000 || value.numero != std::floor(value.numero))
        throw cliArgumentError("cli.testar timeout exige 1..120000 ms.");
      timeout = static_cast<unsigned>(value.numero);
    } else
      throw cliArgumentError("cli.testar opcao desconhecida: " + key);
  }
  const bool hasCommand =
      options.objeto->existe("comando") || options.objeto->existe("command");
  if (!hasCommand)
    throw cliArgumentError("cli.testar exige comando explicito.");
  int code = 0;
  bool timedOut = false;
  std::string output, error;
  {
    Capture capture;
    std::istringstream stream(input);
    jls::io::InputScope simulated(stream);
    jls::execution::ExitStatusScope restoreExit;
    try {
      jls::cancellation::Scope deadline{std::chrono::milliseconds(timeout)};
      code = static_cast<int>(app.executeCommand(argv).numero);
      jls::cancellation::check();
    } catch (const JLRuntimeError &e) {
      timedOut = e.category == "timeout";
      code = timedOut ? 124 : 2;
      std::cerr << e.what() << '\n';
    } catch (const std::exception &e) {
      code = 1;
      std::cerr << e.what() << '\n';
    }
    if (capture.output.truncated || capture.error.truncated) {
      code = 1;
      std::cerr << "CliTestOutputLimit: saida excedeu 1 MiB.\n";
    }
    output = capture.output.content;
    error = capture.error.content;
  }
  auto o = std::make_shared<Object>();
  for (auto k : {"codigo", "code", "exitCode"})
    o->definir(k, Value::fromNumber(code));
  for (auto k : {"saida", "stdout", "output"})
    o->definir(k, Value::fromString(output));
  for (auto k : {"erros", "stderr", "error"})
    o->definir(k, Value::fromString(error));
  o->definir("timedOut", Value::fromBoolean(timedOut));
  return Value::fromOwnedObject(std::move(o));
}

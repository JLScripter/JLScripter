#include "std/test/test_module.hpp"
#include "runtime/concurrency/async_value.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/error_value.hpp"
#include "runtime/core/function.hpp"
#include "runtime/core/module.hpp"
#include "std/common/module_utils.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <mutex>
#include <set>
namespace {
struct Session {
  std::mutex mutex;
  TestSummary summary;
  TestOptions options;
  std::vector<Value> records;
};
thread_local std::shared_ptr<Session> collector;
thread_local std::weak_ptr<Session> latest;
thread_local std::string source = "<terminal>";
[[noreturn]] void fail(const std::string &message) {
  JLRuntimeError error(JLErrorCode::ARGUMENT, "TestAssertionError: " + message,
                       "test");
  error.category = "assertion";
  throw error;
}
std::string display(const Value &value) {
  try {
    const auto text =
        value.tipo == ValueType::STRING ? value.texto : value.toJson();
    return text.size() > 4096 ? text.substr(0, 4096) + "..." : text;
  } catch (const std::exception &e) {
    return "<representacao indisponivel: " + std::string(e.what()) + ">";
  }
}
bool equal(const Value &a, const Value &b, std::string &path,
           unsigned depth = 0) {
  if (depth > 64)
    fail("estrutura ciclica ou profunda na comparacao: " + path);
  if (a.tipo != b.tipo)
    return false;
  if (a.tipo == ValueType::OBJECT && a.objeto && b.objeto) {
    if (a.objeto->tamanho() != b.objeto->tamanho())
      return false;
    for (const auto &name : a.objeto->ordem()) {
      auto previous = path;
      path += "." + name;
      if (!b.objeto->existe(name) ||
          !equal(a.objeto->obter(name), b.objeto->obter(name), path, depth + 1))
        return false;
      path = previous;
    }
    return true;
  }
  if (a.tipo == ValueType::LISTA && a.lista && b.lista) {
    if (a.lista->valores.size() != b.lista->valores.size())
      return false;
    for (std::size_t i = 0; i < a.lista->valores.size(); ++i) {
      auto previous = path;
      path += "[" + std::to_string(i) + "]";
      if (!equal(a.lista->valores[i], b.lista->valores[i], path, depth + 1))
        return false;
      path = previous;
    }
    return true;
  }
  return a == b;
}
Value invoke(const TestModule::Callback &callback) {
  auto result = callback({});
  if (result.tipo == ValueType::NATIVE_OBJECT)
    if (auto pending = std::dynamic_pointer_cast<AsyncValue>(result.nativo)) {
      auto context = pending->context();
      if (!context)
        fail("contexto assincrono indisponivel.");
      return context->await(pending);
    }
  return result;
}
void record(const std::shared_ptr<Session> &session, const Value &value,
            int status) {
  if (!session)
    return;
  std::lock_guard<std::mutex> lock(session->mutex);
  if (status == 1)
    ++session->summary.aprovados;
  else if (status == 0)
    ++session->summary.falhos;
  else
    ++session->summary.ignorados;
  session->records.push_back(value);
}
Value report(const std::shared_ptr<Session> &session) {
  auto result = std::make_shared<Object>();
  auto tests = std::make_shared<List>();
  if (session) {
    std::lock_guard<std::mutex> lock(session->mutex);
    result->definir("passed", Value::fromNumber(session->summary.aprovados));
    result->definir("failed", Value::fromNumber(session->summary.falhos));
    result->definir("skipped", Value::fromNumber(session->summary.ignorados));
    tests->valores = session->records;
  } else {
    result->definir("passed", Value::fromNumber(0));
    result->definir("failed", Value::fromNumber(0));
    result->definir("skipped", Value::fromNumber(0));
  }
  result->definir("tests", Value::fromOwnedLista(tests));
  return Value::fromOwnedObject(result);
}
TestOptions options(const Value &value, TestOptions initial) {
  if (value.tipo != ValueType::OBJECT || !value.objeto)
    fail("configuracao deve ser objeto.");
  std::set<std::string> seen;
  for (const auto &field : value.objeto->itens()) {
    auto name = field.first;
    if (name == "filtro")
      name = "filter";
    if (name == "grupo")
      name = "group";
    if (name == "formato")
      name = "format";
    if (!seen.insert(name).second)
      fail("opcao duplicada.");
    const auto &v = field.second;
    if (name == "timeout") {
      const auto n = v.tipo == ValueType::DURATION
                         ? static_cast<double>(v.duracaoMs)
                     : v.tipo == ValueType::NUMBER ? v.numero
                                                   : -1;
      if (!std::isfinite(n) || n < 1 || n > 120000 || std::floor(n) != n)
        fail("timeout deve ser inteiro 1..120000 ms.");
      initial.timeoutMs = static_cast<int>(n);
    } else {
      if (v.tipo != ValueType::STRING)
        fail("opcao exige texto.");
      if (name == "filter")
        initial.filter = v.texto;
      else if (name == "group")
        initial.group = v.texto;
      else if (name == "format") {
        if (v.texto != "json" && v.texto != "text" && v.texto != "texto")
          fail("formato invalido.");
        initial.json = v.texto == "json";
      } else
        fail("opcao desconhecida.");
    }
  }
  return initial;
}
} // namespace
void TestModule::reiniciar(TestOptions value) {
  collector = std::make_shared<Session>();
  collector->options = std::move(value);
  latest = collector;
}
void TestModule::finalizarSessao() {
  collector.reset();
  latest.reset();
}
std::string TestModule::origem(std::string path) {
  auto old = source;
  source = std::move(path);
  return old;
}
TestSummary TestModule::resumo() {
  auto session = collector ? collector : latest.lock();
  if (!session)
    return {};
  std::lock_guard<std::mutex> lock(session->mutex);
  return session->summary;
}
Value TestModule::relatorio() {
  return report(collector ? collector : latest.lock());
}
Module *TestModule::criar(CallbackFactory factory) {
  auto *module = new Module("test");
  auto session = std::make_shared<Session>();
  auto aggregate = collector;
  const auto file = source;
  if (aggregate)
    session->options = aggregate->options;
  latest = session;
  module->definirNativo("__call", [factory, session, aggregate,
                                   file](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 3, "test");
    const auto name = ModuleUtils::texto(a, 0, "test");
    if (a[1].tipo != ValueType::FUNCTION || !a[1].funcao)
      fail("teste exige callback.");
    TestOptions settings;
    {
      std::lock_guard<std::mutex> lock(session->mutex);
      settings = session->options;
    }
    std::string group;
    if (a.size() == 3) {
      auto local = options(a[2], settings);
      group = (a[2].objeto->existe("group") || a[2].objeto->existe("grupo"))
                  ? local.group
                  : "";
      settings.timeoutMs = local.timeoutMs;
    }
    auto item = std::make_shared<Object>();
    item->definir("name", Value::fromString(name));
    item->definir("group", Value::fromString(group));
    item->definir("file", Value::fromString(file));
    item->definir("line", Value::null());
    auto stored = Value::fromOwnedObject(item);
    if ((!settings.filter.empty() &&
         name.find(settings.filter) == std::string::npos) ||
        (!settings.group.empty() && settings.group != group)) {
      item->definir("status", Value::fromString("skipped"));
      record(session, stored, -1);
      record(aggregate, stored, -1);
      return Value::fromBoolean(true);
    }
    const auto start = std::chrono::steady_clock::now();
    std::string message, code;
    bool passed = false;
    try {
      jls::cancellation::Scope deadline(
          std::chrono::milliseconds(settings.timeoutMs));
      invoke(factory(a[1].funcao));
      jls::cancellation::check();
      passed = true;
    } catch (const std::exception &e) {
      message = e.what();
      const auto typed = dynamic_cast<const JLRuntimeError *>(&e);
      code = JLError::identificador(
          typed ? typed->code : JLError::analisar(e.what(), file).code);
    }
    const auto elapsed = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - start)
                             .count();
    item->definir("durationMs", Value::fromNumber(elapsed));
    item->definir("status", Value::fromString(passed ? "passed" : "failed"));
    item->definir("message", Value::fromString(message));
    item->definir("code",
                  code.empty() ? Value::null() : Value::fromString(code));
    record(session, stored, passed ? 1 : 0);
    record(aggregate, stored, passed ? 1 : 0);
    if (!settings.json) {
      static std::mutex outputMutex;
      std::lock_guard<std::mutex> lock(outputMutex);
      std::cout << (passed ? "✓ " : "✗ ") << name << " (" << elapsed
                << " ms)\n";
      if (!passed)
        std::cout << message << "\nArquivo: " << file << '\n';
    }
    return Value::fromBoolean(passed);
  });
  module->definirNativo("igual", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 2, "test.equal");
    std::string path = "$";
    if (!equal(a[0], a[1], path))
      fail("Esperado: " + display(a[1]) + "\nRecebido: " + display(a[0]) +
           "\nDiferenca: " + path);
    return Value{};
  });
  module->definirNativo("diferente", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 2, "test.notEqual");
    std::string path = "$";
    if (equal(a[0], a[1], path))
      fail("Os valores deveriam ser diferentes.");
    return Value{};
  });
  module->definirNativo("verdadeiro", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 1, "test.isTrue");
    if (!a[0].verdadeiro())
      fail("Esperado valor verdadeiro, recebido: " + display(a[0]));
    return Value{};
  });
  module->definirNativo("falso", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 1, "test.isFalse");
    if (a[0].verdadeiro())
      fail("Esperado valor falso, recebido: " + display(a[0]));
    return Value{};
  });
  module->definirNativo("maior", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 2, "test.greater");
    if (a[0].tipo != ValueType::NUMBER || a[1].tipo != ValueType::NUMBER ||
        !(a[0].numero > a[1].numero))
      fail("Comparacao maior falhou.");
    return Value{};
  });
  module->definirNativo("menor", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 2, "test.less");
    if (a[0].tipo != ValueType::NUMBER || a[1].tipo != ValueType::NUMBER ||
        !(a[0].numero < a[1].numero))
      fail("Comparacao menor falhou.");
    return Value{};
  });
  module->definirNativo("nulo", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 1, "test.isNull");
    if (a[0].tipo != ValueType::NULL_VALUE)
      fail("Esperado nulo.");
    return Value{};
  });
  module->definirNativo("naoNulo", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 1, "test.isNotNull");
    if (a[0].tipo == ValueType::NULL_VALUE)
      fail("Nao deveria ser nulo.");
    return Value{};
  });
  module->definirNativo("contem", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 2, 2, "test.contains");
    if (a[0].tipo != ValueType::LISTA || !a[0].lista)
      fail("contem exige lista.");
    for (const auto &item : a[0].lista->valores) {
      std::string path = "$";
      if (equal(item, a[1], path))
        return Value{};
    }
    fail("Lista nao contem: " + display(a[1]));
  });
  module->definirNativo("erro", [factory](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 2, "test.throws");
    if (a[0].tipo != ValueType::FUNCTION || !a[0].funcao)
      fail("erro exige funcao.");
    try {
      invoke(factory(a[0].funcao));
    } catch (const std::exception &e) {
      if (a.size() == 1)
        return Value{};
      const auto typed = dynamic_cast<const JLRuntimeError *>(&e);
      const auto diagnostic = typed ? JLError::analisar(*typed, source)
                                    : JLError::analisar(e.what(), source);
      const auto code = JLError::identificador(diagnostic.code);
      if (a[1].tipo == ValueType::STRING) {
        if (a[1].texto != code)
          fail("Codigo esperado: " + a[1].texto + "; recebido: " + code);
        return Value{};
      }
      if (a[1].tipo != ValueType::OBJECT || !a[1].objeto)
        fail("filtro de erro deve ser codigo ou objeto.");
      for (const auto &field : a[1].objeto->itens()) {
        if (field.second.tipo != ValueType::STRING)
          fail("filtro exige texto.");
        auto name = field.first;
        auto expected = field.second.texto;
        std::string actual;
        if (name == "code" || name == "codigo")
          actual = code;
        else if (name == "category" || name == "categoria")
          actual = typed ? typed->category : "legacy";
        else if (name == "type" || name == "tipo") {
          if (auto value = dynamic_cast<const ValueError *>(&e)) {
            auto error =
                std::dynamic_pointer_cast<ErrorValue>(value->detail.nativo);
            actual = error ? error->info.type : "user";
          } else
            actual = typed ? typed->category : "legacy";
        } else if (name == "message" || name == "mensagem") {
          if (std::string(e.what()).find(expected) == std::string::npos)
            fail("Mensagem de erro diferente da esperada.");
          continue;
        } else
          fail("filtro de erro desconhecido.");
        if (actual != expected)
          fail("Erro esperado em " + name + ": " + expected +
               "; recebido: " + actual);
      }
      return Value{};
    }
    fail("Era esperado que a funcao lancasse um erro.");
  });
  module->definirNativo("configurar", [session](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 1, "test.configure");
    std::lock_guard<std::mutex> lock(session->mutex);
    session->options = options(a[0], session->options);
    return Value::fromBoolean(true);
  });
  module->definirAliasNativo("configure", "configurar");
  module->definirNativo("relatorio", [session](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 0, 0, "test.report");
    return report(session);
  });
  module->definirAliasNativo("report", "relatorio");
  module->definirAliasNativo("resumo", "relatorio");
  module->definirAliasNativo("summary", "relatorio");
  for (const auto &[alias, original] :
       std::vector<std::pair<std::string, std::string>>{
           {"equal", "igual"},
           {"notEqual", "diferente"},
           {"isTrue", "verdadeiro"},
           {"isFalse", "falso"},
           {"greater", "maior"},
           {"less", "menor"},
           {"isNull", "nulo"},
           {"isNotNull", "naoNulo"},
           {"contains", "contem"},
           {"throws", "erro"}})
    module->definirAliasNativo(alias, original);
  return module;
}

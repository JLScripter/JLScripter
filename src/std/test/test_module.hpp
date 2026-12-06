#pragma once

#include <functional>
#include <string>
#include <vector>

class Function;
class Module;
class Value;

struct TestSummary {
  int aprovados = 0;
  int falhos = 0;
  int ignorados = 0;
};
struct TestOptions {
  std::string filter, group;
  int timeoutMs = 5000;
  bool json = false;
};

class TestModule {
public:
  using Callback = std::function<Value(const std::vector<Value> &)>;
  using CallbackFactory = std::function<Callback(Function *)>;
  static Module *criar(CallbackFactory criarCallback);
  static void reiniciar(TestOptions options = {});
  static void finalizarSessao();
  static std::string origem(std::string path);
  static Value relatorio();
  static TestSummary resumo();
};

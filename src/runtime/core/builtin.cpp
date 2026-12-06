#include "runtime/core/builtin.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/text/utf8.hpp"

#include "diagnostics/runtime_error.hpp"
#include "network/http/server/api_functions.hpp"
#include "runtime/collections/collection_methods.hpp"
#include "runtime/core/error_value.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/core/native_object.hpp"
#include "runtime/core/module.hpp"
#include "runtime/math/native_math.hpp"
#include "std/console/console.hpp"
#include "std/style/style_renderer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <utility>

std::unordered_map<std::string, Builtin::Funcao> Builtin::funcoes;

//==================================================
// Utilitário
//==================================================

void Builtin::verificarArgumentos(const std::vector<Value> &argumentos,
                                  size_t minimo) {
  if (argumentos.size() < minimo) {
    throw std::runtime_error("Quantidade de argumentos invalida.");
  }
}

//==================================================
// Inicialização
//==================================================

void Builtin::iniciar() {
  static std::once_flag initialized;
  std::call_once(initialized, [] {
    registrarConsole();
    registrarConversoes();
    registrarApi();
    funcoes["erro"] = [](const std::vector<Value> &args) {
      NativeValidation::count(args.size(), 1, 1, "erro");
      if (args[0].tipo != ValueType::STRING)
        throw JLRuntimeError(JLErrorCode::TYPE, "erro/error exige texto.");
      return errorValue("Error", args[0].texto);
    };
    funcoes["error"] = funcoes["erro"];
    funcoes["tipoDe"] = [](const std::vector<Value>& a){ NativeValidation::count(a.size(),1,1,"tipoDe");return Value::fromString(NativeValidation::typeName(a[0].tipo));};
    funcoes["ehTexto"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehTexto");return Value::fromBoolean(a[0].tipo==ValueType::STRING);};
    funcoes["ehNumero"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehNumero");return Value::fromBoolean(a[0].tipo==ValueType::NUMBER);};
    funcoes["ehLista"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehLista");return Value::fromBoolean(a[0].tipo==ValueType::LISTA);};
    funcoes["ehObjeto"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehObjeto");return Value::fromBoolean(a[0].tipo==ValueType::OBJECT);};
    funcoes["ehBooleano"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehBooleano");return Value::fromBoolean(a[0].tipo==ValueType::BOOLEAN);};
    funcoes["ehNulo"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehNulo");return Value::fromBoolean(a[0].tipo==ValueType::NULL_VALUE);};
    funcoes["ehFuncao"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehFuncao");return Value::fromBoolean(a[0].tipo==ValueType::FUNCTION);};
    funcoes["ehFinito"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehFinito");return Value::fromBoolean(a[0].tipo==ValueType::NUMBER && std::isfinite(a[0].numero));};
    funcoes["ehInteiro"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"ehInteiro");return Value::fromBoolean(a[0].tipo==ValueType::NUMBER && std::isfinite(a[0].numero) && std::floor(a[0].numero)==a[0].numero);};
    funcoes["chavesObjeto"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"chavesObjeto");if(a[0].tipo!=ValueType::OBJECT||!a[0].objeto)throw std::runtime_error("chavesObjeto exige objeto");auto l=std::make_shared<List>();for(auto& k:a[0].objeto->ordem())l->adicionar(Value::fromString(k));return Value::fromOwnedLista(l);};
    funcoes["valoresObjeto"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),1,1,"valoresObjeto");if(a[0].tipo!=ValueType::OBJECT||!a[0].objeto)throw std::runtime_error("valoresObjeto exige objeto");auto l=std::make_shared<List>();for(auto& k:a[0].objeto->ordem())l->adicionar(a[0].objeto->obter(k));return Value::fromOwnedLista(l);};
    funcoes["intervalo"] = [](const std::vector<Value>& a){NativeValidation::count(a.size(),2,3,"intervalo");for(auto& v:a)if(v.tipo!=ValueType::NUMBER||!std::isfinite(v.numero)||std::floor(v.numero)!=v.numero||std::abs(v.numero)>9007199254740991.)throw std::runtime_error("intervalo exige inteiros seguros");double first=a[0].numero,last=a[1].numero,step=a.size()==3?a[2].numero:1;if(step==0)throw std::runtime_error("intervalo: passo zero");auto l=std::make_shared<List>();for(double i=first;step>0?i<last:i>last;i+=step){if(l->valores.size()>=1000000)throw std::runtime_error("intervalo: limite de 1000000 elementos");l->adicionar(Value::fromNumber(i));}return Value::fromOwnedLista(l);};
    funcoes["isString"]=funcoes["ehTexto"];funcoes["isNumber"]=funcoes["ehNumero"];funcoes["isList"]=funcoes["ehLista"];funcoes["isObject"]=funcoes["ehObjeto"];funcoes["isBoolean"]=funcoes["ehBooleano"];funcoes["isNull"]=funcoes["ehNulo"];funcoes["isFunction"]=funcoes["ehFuncao"];funcoes["isFinite"]=funcoes["ehFinito"];funcoes["isInteger"]=funcoes["ehInteiro"];funcoes["typeOf"]=funcoes["tipoDe"];funcoes["objectKeys"]=funcoes["chavesObjeto"];funcoes["objectValues"]=funcoes["valoresObjeto"];funcoes["range"]=funcoes["intervalo"];

  });
}

std::vector<std::string> Builtin::nomes() {
  iniciar();
  std::vector<std::string> names;
  for (const auto &item : funcoes)
    names.push_back(item.first);
  const auto math = NativeMath::nomes();
  names.insert(names.end(), math.begin(), math.end());
  std::sort(names.begin(), names.end());
  return names;
}

//==================================================
// Consulta
//==================================================

bool Builtin::existe(const std::string &nome) {
  return funcoes.find(nome) != funcoes.end() || NativeMath::existe(nome);
}

//==================================================
// Execução
//==================================================

Value Builtin::executar(const std::string &nome,
                        const std::vector<Value> &argumentos) {
  auto it = funcoes.find(nome);

  if (it == funcoes.end()) {
    if (NativeMath::existe(nome)) return NativeMath::modulo().executarNativo(nome, argumentos);
    throw std::runtime_error("Funcao nativa '" + nome + "' nao encontrada.");
  }

  return it->second(argumentos);
}

Value Builtin::executar(const std::string &nome,
                        const CallArguments &argumentos) {
  if (NativeMath::existe(nome) && !funcoes.count(nome))
    return NativeMath::modulo().executarNativo(nome, argumentos);
  if (argumentos.hasNamed())
    throw std::runtime_error("ArgumentError: a função nativa '" + nome +
                             "' não declara argumentos nomeados.");
  return executar(nome, argumentos.positional);
}

//==================================================
// Console
//==================================================

void Builtin::registrarConsole() {
  // mostrar(...)
  auto mostrarFunc = [](const std::vector<Value> &argumentos) {
    for (size_t i = 0; i < argumentos.size(); i++) {
      // Funcao sem "retorne" explicito nao gera saida quando
      // passada a mostrar(): ex.: mostrar(test()) onde test()
      // apenas imprime algo internamente.
      if (argumentos[i].tipo == ValueType::VOID)
        continue;

      Console::mostrar(renderStyledValue(argumentos[i]));

      if (i + 1 < argumentos.size()) {
        Console::mostrar(" ");
      }
    }

    return Value::null();
  };

  funcoes["mostrar"] = mostrarFunc;
  funcoes["show"] = mostrarFunc;

  // Input is read once, at the call, and the binding receives a real String.
  // Both public entry points share the console's terminal/editor transport.
  auto inputFunc = [](const std::vector<Value> &argumentos) {
    NativeValidation::count(argumentos.size(), 0, 1, "console.input");
    const std::string prompt =
        argumentos.empty() ? "" : argumentos[0].toString();
    return Value::fromString(Console::entrada(prompt));
  };
  funcoes["chat"] = inputFunc;
  funcoes["ler"] = inputFunc;

  // limpar()
  funcoes["limpar"] = [](const std::vector<Value> &) {
    Console::limpar();

    return Value::null();
  };

  // esperar()
  auto esperarFunc = [](const std::vector<Value> &argumentos) {
    if (argumentos.size() != 1)
      throw std::runtime_error(
          "esperar()/wait() espera exatamente uma duração.");
    long long milissegundos = 0;
    if (argumentos[0].tipo == ValueType::DURATION)
      milissegundos = argumentos[0].duracaoMs;
    else if (argumentos[0].tipo == ValueType::NUMBER)
      milissegundos = static_cast<long long>(argumentos[0].numero);
    else
      throw std::runtime_error(
          "esperar()/wait() espera uma duração, como 500 ms ou 2 segundos.");
    if (milissegundos < 0 || milissegundos > 2147483647LL)
      throw std::runtime_error(
          "esperar()/wait() recebeu uma duração inválida.");
    Console::esperarMs(static_cast<int>(milissegundos));

    return Value::null();
  };

  funcoes["esperar"] = esperarFunc;
  funcoes["wait"] = esperarFunc;

  funcoes["pausar"] = [](const std::vector<Value> &argumentos) {
    Console::mostrar(argumentos.empty() ? "Pressione Enter para continuar..."
                                        : argumentos[0].toString());
    Console::entrada();
    return Value::null();
  };

  funcoes["titulo"] = [](const std::vector<Value> &argumentos) {
    Builtin::verificarArgumentos(argumentos, 1);
    Console::definirTitulo(argumentos[0].toString());
    return Value::null();
  };

  funcoes["mostrarErro"] = [](const std::vector<Value> &argumentos) {
    Builtin::verificarArgumentos(argumentos, 1);
    Console::erro(argumentos[0].toString());
    return Value::null();
  };
  funcoes["mostrarAviso"] = [](const std::vector<Value> &argumentos) {
    Builtin::verificarArgumentos(argumentos, 1);
    Console::aviso(argumentos[0].toString());
    return Value::null();
  };
  funcoes["mostrarSucesso"] = [](const std::vector<Value> &argumentos) {
    Builtin::verificarArgumentos(argumentos, 1);
    Console::sucesso(argumentos[0].toString());
    return Value::null();
  };
  funcoes["carregando"] = [](const std::vector<Value> &argumentos) {
    Console::info(argumentos.empty() ? "Carregando..."
                                     : argumentos[0].toString());
    return Value::null();
  };
  funcoes["progresso"] = [](const std::vector<Value> &argumentos) {
    Builtin::verificarArgumentos(argumentos, 2);
    const double total = argumentos[1].numero;
    if (total <= 0)
      throw std::runtime_error("progresso() exige total maior que zero.");
    const int percentual = static_cast<int>(
        std::max(0.0, std::min(100.0, argumentos[0].numero * 100.0 / total)));
    Console::info("Progresso: " + std::to_string(percentual) + "%");
    return Value::null();
  };

  auto confirmar = [](const std::vector<Value> &argumentos) {
    if (!argumentos.empty())
      Console::mostrar(argumentos[0].toString() + " (s/n)");
    std::string resposta = Console::entrada();
    std::transform(
        resposta.begin(), resposta.end(), resposta.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return Value::fromBoolean(resposta == "s" || resposta == "sim" ||
                              resposta == "y" || resposta == "yes");
  };
  funcoes["confirmar"] = confirmar;
  funcoes["confirm"] = confirmar;
  funcoes["senha"] = [](const std::vector<Value> &argumentos) {
    return Value::fromString(Console::entrada(
        argumentos.empty() ? "" : argumentos[0].toString(), true));
  };
}

//==================================================
// Conversões
//==================================================

void Builtin::registrarConversoes() {
  // str(valor)
  funcoes["str"] = [](const std::vector<Value> &argumentos) {
    if (argumentos.empty()) {
      return Value::fromString("");
    }

    return Value::fromString(argumentos[0].toString());
  };

  // bool(valor)
  funcoes["bool"] = [](const std::vector<Value> &argumentos) {
    if (argumentos.empty()) {
      return Value::fromBoolean(false);
    }

    return Value::fromBoolean(argumentos[0].verdadeiro());
  };

  // int(valor)
  funcoes["int"] = [](const std::vector<Value> &argumentos) {
    if (argumentos.empty()) {
      return Value::fromNumber(0);
    }

    try {
      switch (argumentos[0].tipo) {
      case ValueType::NUMBER:
        if (!std::isfinite(argumentos[0].numero) ||
            std::fabs(argumentos[0].numero) > 9007199254740991.0)
          throw JLRuntimeError(JLErrorCode::ARGUMENT,
                               "int(): numero fora do intervalo inteiro exato "
                               "(+/- 9007199254740991).",
                               "int");
        return Value::fromNumber(std::trunc(argumentos[0].numero));

      case ValueType::BOOLEAN:
        return Value::fromNumber(argumentos[0].booleano ? 1 : 0);

      case ValueType::STRING:
        return Collections::call(
            Collections::call(argumentos[0], "trim", {}, {}), "toInt", {}, {});

      default:
        return Value::fromNumber(0);
      }
    } catch (const JLRuntimeError &) {
      throw;
    } catch (const std::exception &) {
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "Nao foi possivel converter para inteiro.", "int");
    }
  };

  // float(valor)
  funcoes["float"] = [](const std::vector<Value> &argumentos) {
    if (argumentos.empty()) {
      return Value::fromNumber(0);
    }

    try {
      switch (argumentos[0].tipo) {
      case ValueType::NUMBER:
        return Value::fromNumber(argumentos[0].numero);

      case ValueType::BOOLEAN:
        return Value::fromNumber(argumentos[0].booleano ? 1.0 : 0.0);

      case ValueType::STRING:
        return Collections::call(
            Collections::call(argumentos[0], "trim", {}, {}), "toFloat", {},
            {});

      default:
        return Value::fromNumber(0);
      }
    } catch (const JLRuntimeError &) {
      throw;
    } catch (const std::exception &) {
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "Nao foi possivel converter para decimal.", "float");
    }
  };
}
void Builtin::registrarApi() {
  // api(url) é a forma nativa oficial para GET.
  // O cliente HTTP é capacidade nativa da linguagem (network/http).
  funcoes["api"] = [](const std::vector<Value> &argumentos) {
    if (argumentos.size() != 1)
      throw std::runtime_error("api(url) espera uma URL HTTPS.");
    return consultarUrlValor(argumentos[0].toString());
  };

  // api.requisitar / requisitar() também ficam disponíveis globalmente.
  funcoes["requisitar"] = [](const std::vector<Value> &argumentos) {
    if (argumentos.size() < 2)
      throw std::runtime_error("requisitar(metodo, url[, corpo[, cabecalhos]]) "
                               "espera ao menos 2 argumentos.");
    const std::string metodo = argumentos[0].toString();
    const std::string url = argumentos[1].toString();
    const Value corpo = argumentos.size() > 2 ? argumentos[2] : Value();
    const Value cabecalhos = argumentos.size() > 3 ? argumentos[3] : Value();
    return requisicaoValor(metodo, url, corpo, cabecalhos);
  };

  funcoes["criarApi"] = [](const std::vector<Value> &argumentos) {
    NativeValidation::count(argumentos.size(), 0, 1, "criarApi");
    if (!argumentos.empty()) {
      ParameterSpec port("port", {ValueType::NUMBER});
      port.minimum = 1;
      port.maximum = 65535;
      NativeValidation::parameter(argumentos[0], port, "criarApi");
      if (std::trunc(argumentos[0].numero) != argumentos[0].numero)
        throw JLRuntimeError(JLErrorCode::ARGUMENT,
                             "A porta deve ser um numero inteiro.", "criarApi",
                             "port");
    }
    const int porta =
        argumentos.empty() ? 3000 : static_cast<int>(argumentos[0].numero);
    return criarApiValor(porta);
  };
}

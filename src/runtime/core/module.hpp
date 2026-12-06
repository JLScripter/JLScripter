#pragma once

#include "runtime/core/call_arguments.hpp"
#include "runtime/core/function_spec.hpp"
#include "runtime/core/value.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Module {
private:
  using NativeMethod = std::function<Value(const std::vector<Value> &)>;
  using NamedNativeMethod = std::function<Value(const CallArguments &)>;

  struct NamedNativeEntry {
    std::vector<std::string> parameters;
    NamedNativeMethod method;
  };

  std::string nome;

  std::unordered_map<std::string, Value> membros;

  std::unordered_map<std::string, NativeMethod> metodosNativos;
  std::unordered_map<std::string, NamedNativeEntry> metodosNativosNomeados;
  std::unordered_set<std::string> membrosPrivados;
  std::vector<std::unique_ptr<Module>> submodulos;
  struct SpecEntry {
    FunctionSpec spec;
    NativeMethod method;
  };
  std::unordered_map<std::string, std::shared_ptr<const SpecEntry>>
      metodosEspecificados;

public:
  Module(const std::string &nome);

  const std::string &getNome() const;
  std::vector<std::string> nomesPublicos() const;

  void definir(const std::string &nome, const Value &valor,
               bool privado = false);

  void atribuir(const std::string &nome, const Value &valor);

  Value obter(const std::string &nome);

  bool existe(const std::string &nome);

  void definirNativo(const std::string &nome, NativeMethod metodo);
  // Values borrow module pointers; namespace ownership belongs to its parent.
  void definirSubmodulo(const std::string &nome,
                        std::unique_ptr<Module> modulo);
  // Only explicit Calc/Core compatibility promotion may replace legacy callbacks.
  // Specified functions, named callbacks and value members still reject collisions.
  void definirNativo(FunctionSpec spec, NativeMethod metodo, bool substituirLegado = false);
  const FunctionSpec *especificacao(const std::string &nome) const;
  void definirAliasNativo(const std::string &alias,
                          const std::string &existente);
  void definirNativoNomeado(const std::string &nome,
                            const std::vector<std::string> &parametros,
                            NamedNativeMethod metodo);
  bool existeNativo(const std::string &nome) const;
  Value executarNativo(const std::string &nome,
                       const std::vector<Value> &argumentos) const;
  Value executarNativo(const std::string &nome,
                       const CallArguments &argumentos) const;
};

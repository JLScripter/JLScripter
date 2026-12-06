#include "runtime/core/module.hpp"
#include <set>

#include <algorithm>
#include <stdexcept>
#include <utility>

Module::Module(const std::string &nome) { this->nome = nome; }

const std::string &Module::getNome() const { return nome; }

void Module::definir(const std::string &nome, const Value &valor,
                     bool privado) {
  membros[nome] = valor;
  if (privado)
    membrosPrivados.insert(nome);
  else
    membrosPrivados.erase(nome);
}

void Module::atribuir(const std::string &nome, const Value &valor) {

  auto it = membros.find(nome);

  if (it == membros.end()) {
    throw std::runtime_error("Membro nao encontrado: " + nome);
  }

  it->second = valor;
}

Value Module::obter(const std::string &nome) {
  if (membrosPrivados.count(nome))
    throw std::runtime_error(
        "Membro privado nao pode ser acessado externamente: " + nome);

  auto it = membros.find(nome);

  if (it == membros.end()) {
    throw std::runtime_error("Membro nao encontrado: " + nome);
  }

  return it->second;
}

bool Module::existe(const std::string &nome) { return membros.count(nome); }

void Module::definirNativo(const std::string &nome, NativeMethod metodo) {
  metodosNativos[nome] = std::move(metodo);
}

void Module::definirSubmodulo(const std::string &name,
                              std::unique_ptr<Module> child) {
  if (!child || membros.count(name))
    throw std::logic_error("Submodulo invalido/duplicado: " + name);
  auto *value = child.get();
  submodulos.push_back(std::move(child));
  try {
    definir(name, Value::fromModule(value));
  } catch (...) {
    submodulos.pop_back();
    throw;
  }
}

void Module::definirAliasNativo(const std::string &alias,
                                const std::string &existente) {
  if (existeNativo(alias) || membros.count(alias))
    throw std::runtime_error("Alias de módulo já registrado: " + alias + ".");
  const auto especificado = metodosEspecificados.find(existente);
  if (especificado != metodosEspecificados.end()) {
    metodosEspecificados.emplace(alias, especificado->second);
    return;
  }
  const auto nativo = metodosNativos.find(existente);
  if (nativo != metodosNativos.end()) {
    metodosNativos.emplace(alias, nativo->second);
    return;
  }
  const auto nomeado = metodosNativosNomeados.find(existente);
  if (nomeado != metodosNativosNomeados.end()) {
    metodosNativosNomeados.emplace(alias, nomeado->second);
    return;
  }
  throw std::runtime_error(
      "Não foi possível criar alias para função inexistente: " + existente +
      ".");
}

void Module::definirNativoNomeado(const std::string &nome,
                                  const std::vector<std::string> &parametros,
                                  NamedNativeMethod metodo) {
  metodosNativosNomeados[nome] = {parametros, std::move(metodo)};
}

bool Module::existeNativo(const std::string &nome) const {
  return metodosEspecificados.count(nome) != 0 ||
         metodosNativos.count(nome) != 0 ||
         metodosNativosNomeados.count(nome) != 0;
}

void Module::definirNativo(FunctionSpec spec, NativeMethod metodo, bool substituirLegado) {
  spec.qualifiedName = nome + "." + spec.name;
  spec.validateDefinition();
  if (!metodo)
    throw std::logic_error("FunctionSpec exige implementacao real.");
  std::vector<std::string> names{spec.name};
  names.insert(names.end(), spec.aliases.begin(), spec.aliases.end());
  std::unordered_set<std::string> unique;
  for (const auto &name : names) {
    const bool legacy = substituirLegado && metodosNativos.count(name) &&
                        !metodosEspecificados.count(name) && !metodosNativosNomeados.count(name);
    if (name.empty() || !unique.insert(name).second || (existeNativo(name) && !legacy) ||
        membros.count(name))
      throw std::logic_error("Funcao/alias nativo duplicado: " + name);
  }
  auto entry = std::make_shared<const SpecEntry>(
      SpecEntry{std::move(spec), std::move(metodo)});
  auto updated = metodosEspecificados;
  for (const auto &name : names)
    updated.emplace(name, entry);
  metodosEspecificados.swap(updated);
  for (const auto &name : names)
    metodosNativos.erase(name);
}

const FunctionSpec *Module::especificacao(const std::string &nome) const {
  const auto found = metodosEspecificados.find(nome);
  return found == metodosEspecificados.end() ? nullptr : &found->second->spec;
}

Value Module::executarNativo(const std::string &nome,
                             const CallArguments &argumentos) const {
  const auto specified = metodosEspecificados.find(nome);
  if (specified != metodosEspecificados.end()) {
    const auto &entry = *specified->second;
    // Aliases share one immutable schema, but diagnostics identify the
    // spelling actually called by the user's program.
    const std::string calledName = this->nome + "." + nome;
    Value result = entry.method(entry.spec.bind(argumentos, calledName));
    entry.spec.validateReturn(result, calledName);
    return result;
  }
  const auto nomeado = metodosNativosNomeados.find(nome);
  if (nomeado != metodosNativosNomeados.end()) {
    for (const auto &item : argumentos.named) {
      const auto parametro =
          std::find(nomeado->second.parameters.begin(),
                    nomeado->second.parameters.end(), item.first);
      if (parametro == nomeado->second.parameters.end())
        throw std::runtime_error("ArgumentError: o argumento '" + item.first +
                                 "' não existe em '" + nome + "'.");
      const size_t indice = static_cast<size_t>(
          std::distance(nomeado->second.parameters.begin(), parametro));
      if (indice < argumentos.positional.size())
        throw std::runtime_error(
            "ArgumentError: o argumento '" + item.first +
            "' foi informado como posicional e também por nome.");
    }
    return nomeado->second.method(argumentos);
  }
  if (argumentos.hasNamed())
    throw std::runtime_error("ArgumentError: a função nativa '" + nome +
                             "' não declara argumentos nomeados.");
  return executarNativo(nome, argumentos.positional);
}

Value Module::executarNativo(const std::string &nome,
                             const std::vector<Value> &argumentos) const {
  if (metodosEspecificados.count(nome))
    return executarNativo(nome, CallArguments{argumentos, {}});
  const auto encontrado = metodosNativos.find(nome);
  if (encontrado == metodosNativos.end())
    throw std::runtime_error("Metodo nativo nao encontrado: " + nome);
  return encontrado->second(argumentos);
}
std::vector<std::string> Module::nomesPublicos() const {
  std::set<std::string> names;
  const auto collect = [&](const auto &values) {
    for (const auto &item : values)
      if (!membrosPrivados.count(item.first) && item.first.rfind("__", 0) != 0)
        names.insert(item.first);
  };
  collect(membros);
  collect(metodosNativos);
  collect(metodosNativosNomeados);
  collect(metodosEspecificados);
  return {names.begin(), names.end()};
}

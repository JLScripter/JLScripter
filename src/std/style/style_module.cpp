#include "std/style/style_module.hpp"

#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_object.hpp"
#include "std/style/style_registry.hpp"
#include "std/style/style_schema.hpp"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace {
using Values = std::unordered_map<std::string, Value>;

void put(std::vector<std::string> &order, Values &values,
         const std::string &key, const Value &value) {
  if (values.count(key) == 0)
    order.push_back(key);
  values[key] = value;
}

std::shared_ptr<StyleObject> styleFromObject(Object *source);

bool hasUniversalMetadata(const Object *source) {
  if (!source)
    return false;
  static const std::unordered_map<std::string, bool> names = {
      {"terminal", true}, {"jlshell", true}, {"ui", true},
      {"effect", true},   {"efeito", true},  {"duracao", true},
      {"duration", true}, {"delay", true},   {"repetir", true},
      {"repeat", true}};
  for (const auto &name : source->ordem())
    if (names.count(name))
      return true;
  return false;
}

Value normalizeTransition(Object *source) {
  auto *result = new Object();
  for (const std::string &name : source->ordem()) {
    const Value value = source->obter(name);
    if (name == "duracao" || name == "duration" || name == "delay") {
      const bool validDuration =
          value.tipo == ValueType::DURATION && value.duracaoMs >= 0;
      const bool validNumber = value.tipo == ValueType::NUMBER &&
                               std::isfinite(value.numero) && value.numero >= 0;
      if (!validDuration && !validNumber)
        throw std::runtime_error("StyleValueError: '" + name +
                                 "' exige uma duração não negativa.");
      result->definir(name == "duration" ? "duracao" : name, value);
    } else if (name == "easing" || name == "propriedade" ||
               name == "property") {
      if (value.tipo != ValueType::STRING)
        throw std::runtime_error("StyleValueError: '" + name +
                                 "' exige texto.");
      result->definir(name == "property" ? "propriedade" : name, value);
    } else
      throw std::runtime_error(
          "StylePropertyError: propriedade de transição desconhecida '" + name +
          "'.");
  }
  return Value::fromObject(result);
}

Value normalizeShadow(Object *source) {
  auto *result = new Object();
  for (const std::string &name : source->ordem()) {
    const Value value = source->obter(name);
    const std::string canonical = name == "color" ? "cor" : name;
    if (canonical != "x" && canonical != "y" && canonical != "blur" &&
        canonical != "spread" && canonical != "cor")
      throw std::runtime_error(
          "StylePropertyError: propriedade de sombra desconhecida '" + name +
          "'.");
    if (canonical == "cor") {
      StyleSchema::validate({canonical, StyleSchema::Kind::Color}, value);
    } else
      StyleSchema::validate({canonical, StyleSchema::Kind::Dimension}, value);
    result->definir(canonical, value);
  }
  return Value::fromObject(result);
}

Value normalizeNested(const StyleSchema::Property &property,
                      const Value &value) {
  if (property.kind == StyleSchema::Kind::State)
    return Value::fromNative(styleFromObject(value.objeto));
  if (property.kind == StyleSchema::Kind::Transition)
    return value.tipo == ValueType::STRING ? value
                                           : normalizeTransition(value.objeto);
  if (property.kind == StyleSchema::Kind::Shadow)
    return value.tipo == ValueType::STRING ? value
                                           : normalizeShadow(value.objeto);
  if (property.kind == StyleSchema::Kind::Responsive) {
    auto *result = new Object();
    for (const std::string &breakpoint : value.objeto->ordem()) {
      const Value entry = value.objeto->obter(breakpoint);
      if (entry.tipo != ValueType::OBJECT || !entry.objeto)
        throw std::runtime_error("StyleValueError: o breakpoint '" +
                                 breakpoint +
                                 "' deve conter um objeto de estilo.");
      result->definir(breakpoint,
                      Value::fromNative(styleFromObject(entry.objeto)));
    }
    return Value::fromObject(result);
  }
  return value;
}

void expandSpacing(std::vector<std::string> &order, Values &values,
                   const std::string &canonical, const Value &value) {
  put(order, values, canonical, value);
  const auto sides = StyleSchema::spacingSides(canonical);
  std::vector<Value> parts;
  if (value.tipo == ValueType::LISTA)
    parts = value.lista->valores;
  else
    parts.push_back(value);
  const Value top = parts[0];
  const Value right = parts.size() > 1 ? parts[1] : top;
  const Value bottom = parts.size() > 2 ? parts[2] : top;
  const Value left = parts.size() > 3 ? parts[3] : right;
  put(order, values, sides[0], top);
  put(order, values, sides[1], right);
  put(order, values, sides[2], bottom);
  put(order, values, sides[3], left);
}

std::shared_ptr<StyleObject> styleFromObject(Object *source) {
  if (!source)
    throw std::runtime_error("ArgumentError: style() exige um objeto.");
  std::vector<std::string> order;
  Values values;
  for (const std::string &name : source->ordem()) {
    const StyleSchema::Property property = StyleSchema::resolve(name);
    const Value raw = source->obter(name);
    StyleSchema::validate(property, raw);
    const Value normalized = normalizeNested(property, raw);
    if (property.kind == StyleSchema::Kind::Spacing &&
        (property.canonical == "margem" || property.canonical == "padding"))
      expandSpacing(order, values, property.canonical, normalized);
    else
      put(order, values, property.canonical, normalized);
  }
  return std::make_shared<StyleObject>(StyleObject::Kind::Style,
                                       std::move(order), std::move(values));
}

std::shared_ptr<StyleObject> themeFromObject(Object *source) {
  if (!source)
    throw std::runtime_error("ArgumentError: style.tema() exige um objeto.");
  std::vector<std::string> order;
  Values values;
  for (const std::string &name : source->ordem())
    put(order, values, name, source->obter(name));
  return std::make_shared<StyleObject>(StyleObject::Kind::Theme,
                                       std::move(order), std::move(values));
}

Object *requireObject(const Value &value, const std::string &function) {
  if (value.tipo != ValueType::OBJECT || !value.objeto)
    throw std::runtime_error("ArgumentError: #style." + function +
                             " exige um objeto.");
  return value.objeto;
}

std::shared_ptr<StyleObject> requireStyle(const Value &value) {
  if (value.tipo != ValueType::NATIVE_OBJECT || !value.nativo)
    throw std::runtime_error(
        "ArgumentError: #style.juntar exige estilos criados por style().");
  auto result = std::dynamic_pointer_cast<StyleObject>(value.nativo);
  if (!result || result->kind() != StyleObject::Kind::Style)
    throw std::runtime_error(
        "ArgumentError: #style.juntar exige estilos, não temas.");
  return result;
}
} // namespace

Module *StyleModule::criar() {
  StyleRegistry::reset();
  auto *module = new Module("style");
  const auto create = [](const std::vector<Value> &arguments) {
    if (arguments.size() == 1) {
      if (arguments[0].tipo == ValueType::OBJECT) {
        auto *object = requireObject(arguments[0], "criar");
        if (hasUniversalMetadata(object))
          return Value::fromNative(
              StyleMetadata::fromObject(object)->toUIStyle());
        return Value::fromNative(styleFromObject(object));
      }
      if (arguments[0].tipo == ValueType::NATIVE_OBJECT &&
          arguments[0].nativo &&
          std::dynamic_pointer_cast<StyleObject>(arguments[0].nativo))
        return arguments[0];
    }
    if (arguments.size() == 2 && arguments[1].tipo == ValueType::OBJECT &&
        arguments[1].objeto) {
      const auto &base = arguments[0];
      if (base.tipo == ValueType::NATIVE_OBJECT && base.nativo) {
        const auto reusable =
            std::dynamic_pointer_cast<StyleObject>(base.nativo);
        if (reusable && reusable->kind() == StyleObject::Kind::Style) {
          if (reusable->metadata() || hasUniversalMetadata(arguments[1].objeto))
            return Value::fromNative(
                StyleMetadata::fromStyleObject(*reusable)
                    ->merged(*StyleMetadata::fromObject(arguments[1].objeto))
                    ->toUIStyle());
          return Value::fromNative(StyleRegistry::compose(
              reusable, styleFromObject(arguments[1].objeto)));
        }
      }
      return applyStyleMetadata(base,
                                StyleMetadata::fromObject(arguments[1].objeto));
    }
    throw std::runtime_error("ArgumentError: style() espera um objeto de "
                             "estilo ou style(valor) { propriedades }.");
  };
  module->definirNativo("__call", create);
  module->definirNativo("criar", create);
  module->definirNativo("create", create);
  module->definirNativo("tema", [](const std::vector<Value> &arguments) {
    if (arguments.size() != 1)
      throw std::runtime_error(
          "ArgumentError: style.tema() espera exatamente um objeto.");
    return Value::fromNative(
        themeFromObject(requireObject(arguments[0], "tema")));
  });
  module->definirNativo("theme", [](const std::vector<Value> &arguments) {
    if (arguments.size() != 1)
      throw std::runtime_error(
          "ArgumentError: style.theme() espera exatamente um objeto.");
    return Value::fromNative(
        themeFromObject(requireObject(arguments[0], "theme")));
  });
  const auto merge = [](const std::vector<Value> &arguments) {
    if (arguments.size() < 2)
      throw std::runtime_error(
          "ArgumentError: style.juntar() exige ao menos dois estilos.");
    std::vector<std::string> order;
    Values values;
    for (const Value &argument : arguments) {
      std::shared_ptr<StyleObject> current;
      if (argument.tipo == ValueType::OBJECT)
        current = styleFromObject(argument.objeto);
      else
        current = requireStyle(argument);
      for (const std::string &key : current->order())
        put(order, values, key, current->properties().at(key));
    }
    return Value::fromNative(std::make_shared<StyleObject>(
        StyleObject::Kind::Style, std::move(order), std::move(values)));
  };
  module->definirNativo("juntar", merge);
  module->definirNativo("merge", merge);
  const auto selector = [](const std::string &kind,
                           const std::vector<Value> &arguments) {
    if (arguments.size() != 2 || arguments[0].tipo != ValueType::STRING ||
        arguments[0].texto.empty())
      throw std::runtime_error("ArgumentError: style." + kind +
                               " exige nome textual e objeto de estilo.");
    std::shared_ptr<StyleObject> result;
    if (arguments[1].tipo == ValueType::OBJECT)
      result = styleFromObject(arguments[1].objeto);
    else
      result = requireStyle(arguments[1]);
    if (kind == "class" || kind == "classe")
      StyleRegistry::setClass(arguments[0].texto, result);
    else if (kind == "type" || kind == "tipo")
      StyleRegistry::setType(arguments[0].texto, result);
    else
      StyleRegistry::setId(arguments[0].texto, result);
    return Value::fromNative(result);
  };
  for (const std::string name : {"class", "classe", "type", "tipo", "id"})
    module->definirNativo(
        name, [name, selector](const std::vector<Value> &arguments) {
          return selector(name, arguments);
        });
  return module;
}

std::shared_ptr<StyleObject> StyleModule::criarEstilo(Object *source) {
  return styleFromObject(source);
}

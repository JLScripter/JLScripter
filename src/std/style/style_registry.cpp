#include "std/style/style_registry.hpp"
#include "std/style/style_metadata.hpp"

#include <algorithm>
#include <sstream>

namespace {
thread_local std::vector<StyleSheet::Rule> ordered;
void record(StyleSheet::Selector kind, const std::string &name,
            const std::shared_ptr<StyleObject> &style) {
  ordered.erase(std::remove_if(ordered.begin(), ordered.end(),
                               [&](const auto &rule) {
                                 return rule.selector == kind &&
                                        rule.name == name;
                               }),
                ordered.end());
  ordered.push_back({kind, name, style, {}});
}

void merge(const std::shared_ptr<StyleObject> &source,
           std::vector<std::string> &order,
           std::unordered_map<std::string, Value> &values) {
  if (!source)
    return;
  for (const std::string &key : source->order()) {
    if (!values.count(key))
      order.push_back(key);
    const auto &incoming = source->properties().at(key);
    const auto old = values.find(key);
    if (old != values.end() && old->second.tipo == ValueType::NATIVE_OBJECT &&
        incoming.tipo == ValueType::NATIVE_OBJECT) {
      const auto base =
          std::dynamic_pointer_cast<StyleObject>(old->second.nativo);
      const auto overlay =
          std::dynamic_pointer_cast<StyleObject>(incoming.nativo);
      if (base && overlay) {
        values[key] = Value::fromNative(StyleRegistry::compose(base, overlay));
        continue;
      }
    }
    values[key] = incoming;
  }
}
} // namespace

void StyleRegistry::reset() { ordered.clear(); }
void StyleRegistry::setClass(const std::string &name,
                             std::shared_ptr<StyleObject> style) {
  record(StyleSheet::Selector::Class, name, style);
}
void StyleRegistry::setType(const std::string &name,
                            std::shared_ptr<StyleObject> style) {
  record(StyleSheet::Selector::Element, name, style);
}
void StyleRegistry::setId(const std::string &name,
                          std::shared_ptr<StyleObject> style) {
  record(StyleSheet::Selector::Id, name, style);
}

std::shared_ptr<StyleObject>
StyleRegistry::resolve(const std::string &type, const std::string &classNames,
                       const std::string &id,
                       const std::shared_ptr<StyleObject> &direct) {
  return StyleSheet(ordered).resolve(type, classNames, id, direct);
}

StyleRegistry::Snapshot StyleRegistry::snapshot() { return {ordered}; }

std::shared_ptr<StyleObject>
StyleRegistry::compose(const std::shared_ptr<StyleObject> &base,
                       const std::shared_ptr<StyleObject> &overlay) {
  std::vector<std::string> order;
  std::unordered_map<std::string, Value> values;
  merge(base, order, values);
  merge(overlay, order, values);
  StyleMetadata::Ptr metadata;
  if ((base && base->metadata()) || (overlay && overlay->metadata())) {
    if (base)
      metadata = StyleMetadata::fromStyleObject(*base);
    if (overlay) {
      auto incoming = StyleMetadata::fromStyleObject(*overlay);
      metadata = metadata ? metadata->merged(*incoming) : std::move(incoming);
    }
  }
  return std::make_shared<StyleObject>(StyleObject::Kind::Style,
                                       std::move(order), std::move(values),
                                       std::move(metadata));
}

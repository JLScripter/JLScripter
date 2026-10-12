#include "std/style/style_registry.hpp"

#include <sstream>

namespace
{
using Map = std::unordered_map<std::string, std::shared_ptr<StyleObject>>;
thread_local Map classes;
thread_local Map types;
thread_local Map ids;

void merge(const std::shared_ptr<StyleObject> &source, std::vector<std::string> &order,
           std::unordered_map<std::string, Value> &values)
{
    if (!source) return;
    for (const std::string &key : source->order())
    {
        if (!values.count(key)) order.push_back(key);
        values[key] = source->properties().at(key);
    }
}
}

void StyleRegistry::reset() { classes.clear(); types.clear(); ids.clear(); }
void StyleRegistry::setClass(const std::string &name, std::shared_ptr<StyleObject> style) { classes[name] = std::move(style); }
void StyleRegistry::setType(const std::string &name, std::shared_ptr<StyleObject> style) { types[name] = std::move(style); }
void StyleRegistry::setId(const std::string &name, std::shared_ptr<StyleObject> style) { ids[name] = std::move(style); }

std::shared_ptr<StyleObject> StyleRegistry::resolve(const std::string &type, const std::string &classNames,
                                                    const std::string &id,
                                                    const std::shared_ptr<StyleObject> &direct)
{
    std::vector<std::string> order;
    std::unordered_map<std::string, Value> values;
    const auto typeStyle = types.find(type);
    if (typeStyle != types.end()) merge(typeStyle->second, order, values);
    std::istringstream input(classNames);
    std::string className;
    while (input >> className)
    {
        const auto found = classes.find(className);
        if (found != classes.end()) merge(found->second, order, values);
    }
    const auto idStyle = ids.find(id);
    if (idStyle != ids.end()) merge(idStyle->second, order, values);
    merge(direct, order, values);
    return std::make_shared<StyleObject>(StyleObject::Kind::Style, std::move(order), std::move(values));
}

std::shared_ptr<StyleObject> StyleRegistry::compose(const std::shared_ptr<StyleObject> &base,
                                                    const std::shared_ptr<StyleObject> &overlay)
{
    std::vector<std::string> order;
    std::unordered_map<std::string, Value> values;
    merge(base, order, values);
    merge(overlay, order, values);
    return std::make_shared<StyleObject>(StyleObject::Kind::Style, std::move(order), std::move(values));
}

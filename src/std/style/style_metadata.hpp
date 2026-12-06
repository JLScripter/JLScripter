#pragma once

#include "runtime/core/value.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class Object;
class StyleObject;

struct StyleEffectMetadata
{
    std::string name;
    std::unordered_map<std::string, Value> options;
};

// Immutable presentation data attached to a logical Value. Copies of Values
// share the immutable metadata; updates create a new metadata instance.
class StyleMetadata final
{
public:
    using Ptr = std::shared_ptr<const StyleMetadata>;
    using Properties = std::unordered_map<std::string, Value>;
    using Contexts = std::unordered_map<std::string, Ptr>;

    StyleMetadata(std::vector<std::string> order, Properties properties,
                  Contexts contexts = {}, std::vector<StyleEffectMetadata> effects = {});

    const std::vector<std::string> &order() const { return propertyOrder; }
    const Properties &properties() const { return propertyValues; }
    const Contexts &contexts() const { return contextValues; }
    const std::vector<StyleEffectMetadata> &effects() const { return effectValues; }
    std::vector<StyleEffectMetadata> allEffects() const;
    bool empty() const;
    Ptr forContext(const std::string &context) const;
    Ptr merged(const StyleMetadata &overrides) const;
    std::shared_ptr<Object> toObject() const;
    std::shared_ptr<StyleObject> toUIStyle() const;

    static Ptr fromObject(const Object *source);
    static Ptr fromStyleObject(const StyleObject &source);

private:
    std::vector<std::string> propertyOrder;
    Properties propertyValues;
    Contexts contextValues;
    std::vector<StyleEffectMetadata> effectValues;
};

Value applyStyleMetadata(Value value, StyleMetadata::Ptr metadata);

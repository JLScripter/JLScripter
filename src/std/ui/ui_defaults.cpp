#include "std/ui/ui_defaults.hpp"

#include "runtime/core/object.hpp"
#include "std/style/style_module.hpp"
#include "std/style/style_registry.hpp"

#include <algorithm>
#include <unordered_map>
#include <utility>

namespace
{
    using Property = std::pair<std::string, Value>;
    using Properties = std::vector<Property>;

    Value text(const char *value) { return Value::fromString(value); }
    Value number(double value) { return Value::fromNumber(value); }

    Value state(const Properties &properties)
    {
        auto *object = new Object();
        for (const auto &[name, value] : properties)
            object->definir(name, value);
        return Value::fromObject(object);
    }

    std::shared_ptr<StyleObject> makeStyle(const Properties &properties)
    {
        Object object;
        for (const auto &[name, value] : properties)
            object.definir(name, value);
        return StyleModule::criarEstilo(&object);
    }

    const std::unordered_map<std::string, std::shared_ptr<StyleObject>> &buildRegistry(bool darkTheme)
    {
        static const auto lightRegistry = []
        {
            std::unordered_map<std::string, std::shared_ptr<StyleObject>> result;
            const auto add = [&](const char *name, Properties properties)
            {
                result.emplace(name, makeStyle(properties));
            };

            const Value surface = text("#ffffff");
            const Value textColor = text("#202124");
            const Value border = text("#cbd2dc");
            const Value accent = text("#4f46e5");
            const Value disabledSurface = text("#f1f3f5");
            const Value disabledText = text("#8b929d");

            add("button", {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"fundo", text("#f3f4f6")},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(6)},
                              {"paddingTopo", number(8)},
                              {"paddingDireita", number(14)},
                              {"paddingBaixo", number(8)},
                              {"paddingEsquerda", number(14)},
                              {"minAltura", number(34)},
                              {"tamanhoFonte", number(14)},
                              {"cursor", text("pointer")},
                              {"hover", state({{"fundo", text("#e9edf5")}, {"bordaCor", text("#aeb8c7")}})},
                              {"active", state({{"fundo", text("#dfe4ec")}, {"bordaCor", text("#98a3b3")}})},
                              {"focus", state({{"bordaCor", accent}, {"bordaLargura", number(2)}})},
                              {"disabled", state({{"fundo", disabledSurface}, {"cor", disabledText}, {"cursor", text("default")}})},
                          });

            const auto inputControl = [&](const char *name, int height)
            {
                add(name, {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"fundo", surface},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(6)},
                              {"paddingTopo", number(8)},
                              {"paddingDireita", number(10)},
                              {"paddingBaixo", number(8)},
                              {"paddingEsquerda", number(10)},
                              {"minAltura", number(height)},
                              {"tamanhoFonte", number(14)},
                              {"hover", state({{"bordaCor", text("#aeb8c7")}})},
                              {"focus", state({{"bordaCor", accent}, {"bordaLargura", number(2)}})},
                              {"disabled", state({{"fundo", disabledSurface}, {"cor", disabledText}})},
                              {"readOnly", state({{"fundo", text("#f8f9fb")}})},
                              {"invalid", state({{"bordaCor", text("#dc2626")}, {"bordaLargura", number(2)}})},
                          });
            };
            inputControl("input", 34);
            inputControl("textarea", 80);

            add("select", {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"fundo", surface},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(6)},
                              {"paddingTopo", number(7)},
                              {"paddingDireita", number(28)},
                              {"paddingBaixo", number(7)},
                              {"paddingEsquerda", number(12)},
                              {"minAltura", number(34)},
                              {"tamanhoFonte", number(14)},
                              {"cursor", text("pointer")},
                              {"hover", state({{"bordaCor", text("#aeb8c7")}})},
                              {"focus", state({{"bordaCor", accent}, {"bordaLargura", number(2)}})},
                              {"disabled", state({{"fundo", disabledSurface}, {"cor", disabledText}, {"cursor", text("default")}})},
                          });

            add("option", {{"cor", textColor}, {"fundo", surface}, {"tamanhoFonte", number(14)}});
            add("checkbox", {
                                {"layout", text("inline")},
                                {"cor", textColor},
                                {"tamanhoFonte", number(14)},
                                {"cursor", text("pointer")},
                                {"paddingTopo", number(4)},
                                {"paddingBaixo", number(4)},
                                {"paddingDireita", number(8)},
                                {"paddingEsquerda", number(24)},
                                {"hover", state({{"cor", text("#111827")}})},
                                {"focus", state({{"bordaCor", accent}})},
                                {"disabled", state({{"cor", disabledText}, {"cursor", text("default")}})},
                            });
            add("radio", {
                             {"layout", text("inline")},
                             {"cor", textColor},
                             {"tamanhoFonte", number(14)},
                             {"cursor", text("pointer")},
                             {"paddingTopo", number(4)},
                             {"paddingBaixo", number(4)},
                             {"paddingDireita", number(8)},
                             {"paddingEsquerda", number(24)},
                             {"hover", state({{"cor", text("#111827")}})},
                             {"focus", state({{"bordaCor", accent}})},
                             {"disabled", state({{"cor", disabledText}, {"cursor", text("default")}})},
                         });
            add("switch", {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"tamanhoFonte", number(14)},
                              {"cursor", text("pointer")},
                          });
            add("progress", {{"layout", text("inline")}, {"cor", accent}, {"fundo", text("#e5e7eb")}, {"raio", number(5)}, {"minAltura", number(10)}});
            add("meter", {{"layout", text("inline")}, {"cor", accent}, {"fundo", text("#e5e7eb")}, {"raio", number(5)}, {"minAltura", number(10)}});
            add("details", {{"layout", text("block")}, {"paddingTopo", number(6)}, {"paddingBaixo", number(6)}});
            add("summary", {{"layout", text("block")}, {"negrito", Value::fromBoolean(true)}, {"cursor", text("pointer")}, {"paddingTopo", number(6)}, {"paddingBaixo", number(6)}});
            add("dialog", {
                              {"layout", text("block")},
                              {"cor", textColor},
                              {"fundo", surface},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(10)},
                              {"padding", number(20)},
                              {"largura", number(480)},
                          });

            for (int level = 1; level <= 6; ++level)
            {
                static constexpr int sizes[] = {32, 28, 24, 20, 18, 16};
                result.emplace("h" + std::to_string(level), makeStyle({
                                                                {"layout", text("block")},
                                                                {"tamanhoFonte", number(sizes[level - 1])},
                                                                {"pesoFonte", text("bold")},
                                                                {"margemTopo", number(0)},
                                                                {"margemBaixo", number(0)},
                                                            }));
            }
            add("body", {{"layout", text("block")}});
            for (const char *name : {"div", "main", "section", "article", "header", "footer", "nav", "form", "fieldset", "p", "hgroup"})
                result.emplace(name, makeStyle({{"layout", text("block")}}));
            for (const char *name : {"span", "em", "i", "strong", "b", "u", "a", "link", "small", "abbr", "time", "code", "kbd", "samp", "label"})
                result.emplace(name, makeStyle({{"layout", text("inline")}}));
            return result;
        }();

        static const auto darkRegistry = []
        {
            std::unordered_map<std::string, std::shared_ptr<StyleObject>> result;
            const auto add = [&](const char *name, Properties properties)
            {
                result.emplace(name, makeStyle(properties));
            };

            const Value surface = text("#1e1e24");
            const Value textColor = text("#f3f4f6");
            const Value border = text("#374151");
            const Value accent = text("#6366f1");
            const Value disabledSurface = text("#2a2b36");
            const Value disabledText = text("#6b7280");

            add("button", {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"fundo", text("#2e303e")},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(6)},
                              {"paddingTopo", number(8)},
                              {"paddingDireita", number(14)},
                              {"paddingBaixo", number(8)},
                              {"paddingEsquerda", number(14)},
                              {"minAltura", number(34)},
                              {"tamanhoFonte", number(14)},
                              {"cursor", text("pointer")},
                              {"hover", state({{"fundo", text("#37394b")}, {"bordaCor", text("#4b5563")}})},
                              {"active", state({{"fundo", text("#42445a")}, {"bordaCor", text("#6b7280")}})},
                              {"focus", state({{"bordaCor", accent}, {"bordaLargura", number(2)}})},
                              {"disabled", state({{"fundo", disabledSurface}, {"cor", disabledText}, {"cursor", text("default")}})},
                          });

            const auto inputControl = [&](const char *name, int height)
            {
                add(name, {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"fundo", text("#181920")},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(6)},
                              {"paddingTopo", number(8)},
                              {"paddingDireita", number(10)},
                              {"paddingBaixo", number(8)},
                              {"paddingEsquerda", number(10)},
                              {"minAltura", number(height)},
                              {"tamanhoFonte", number(14)},
                              {"hover", state({{"bordaCor", text("#4b5563")}})},
                              {"focus", state({{"bordaCor", accent}, {"bordaLargura", number(2)}})},
                              {"disabled", state({{"fundo", disabledSurface}, {"cor", disabledText}})},
                              {"readOnly", state({{"fundo", text("#1f2029")}})},
                              {"invalid", state({{"bordaCor", text("#ef4444")}, {"bordaLargura", number(2)}})},
                          });
            };
            inputControl("input", 34);
            inputControl("textarea", 80);

            add("select", {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"fundo", text("#181920")},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(6)},
                              {"paddingTopo", number(7)},
                              {"paddingDireita", number(28)},
                              {"paddingBaixo", number(7)},
                              {"paddingEsquerda", number(12)},
                              {"minAltura", number(34)},
                              {"tamanhoFonte", number(14)},
                              {"cursor", text("pointer")},
                              {"hover", state({{"bordaCor", text("#4b5563")}})},
                              {"focus", state({{"bordaCor", accent}, {"bordaLargura", number(2)}})},
                              {"disabled", state({{"fundo", disabledSurface}, {"cor", disabledText}, {"cursor", text("default")}})},
                          });

            add("option", {{"cor", textColor}, {"fundo", text("#181920")}, {"tamanhoFonte", number(14)}});
            add("checkbox", {
                                {"layout", text("inline")},
                                {"cor", textColor},
                                {"tamanhoFonte", number(14)},
                                {"cursor", text("pointer")},
                                {"paddingTopo", number(4)},
                                {"paddingBaixo", number(4)},
                                {"paddingDireita", number(8)},
                                {"paddingEsquerda", number(24)},
                                {"hover", state({{"cor", text("#ffffff")}})},
                                {"focus", state({{"bordaCor", accent}})},
                                {"disabled", state({{"cor", disabledText}, {"cursor", text("default")}})},
                            });
            add("radio", {
                             {"layout", text("inline")},
                             {"cor", textColor},
                             {"tamanhoFonte", number(14)},
                             {"cursor", text("pointer")},
                             {"paddingTopo", number(4)},
                             {"paddingBaixo", number(4)},
                             {"paddingDireita", number(8)},
                             {"paddingEsquerda", number(24)},
                             {"hover", state({{"cor", text("#ffffff")}})},
                             {"focus", state({{"bordaCor", accent}})},
                             {"disabled", state({{"cor", disabledText}, {"cursor", text("default")}})},
                         });
            add("switch", {
                              {"layout", text("inline")},
                              {"cor", textColor},
                              {"tamanhoFonte", number(14)},
                              {"cursor", text("pointer")},
                          });
            add("progress", {{"layout", text("inline")}, {"cor", accent}, {"fundo", text("#374151")}, {"raio", number(5)}, {"minAltura", number(10)}});
            add("meter", {{"layout", text("inline")}, {"cor", accent}, {"fundo", text("#374151")}, {"raio", number(5)}, {"minAltura", number(10)}});
            add("details", {{"layout", text("block")}, {"paddingTopo", number(6)}, {"paddingBaixo", number(6)}});
            add("summary", {{"layout", text("block")}, {"negrito", Value::fromBoolean(true)}, {"cursor", text("pointer")}, {"paddingTopo", number(6)}, {"paddingBaixo", number(6)}});
            add("dialog", {
                              {"layout", text("block")},
                              {"cor", textColor},
                              {"fundo", surface},
                              {"bordaCor", border},
                              {"bordaLargura", number(1)},
                              {"raio", number(10)},
                              {"padding", number(20)},
                              {"largura", number(480)},
                          });

            for (int level = 1; level <= 6; ++level)
            {
                static constexpr int sizes[] = {32, 28, 24, 20, 18, 16};
                result.emplace("h" + std::to_string(level), makeStyle({
                                                                {"layout", text("block")},
                                                                {"tamanhoFonte", number(sizes[level - 1])},
                                                                {"pesoFonte", text("bold")},
                                                                {"margemTopo", number(0)},
                                                                {"margemBaixo", number(0)},
                                                            }));
            }
            add("body", {{"layout", text("block")}});
            for (const char *name : {"div", "main", "section", "article", "header", "footer", "nav", "form", "fieldset", "p", "hgroup"})
                result.emplace(name, makeStyle({{"layout", text("block")}}));
            for (const char *name : {"span", "em", "i", "strong", "b", "u", "a", "link", "small", "abbr", "time", "code", "kbd", "samp", "label"})
                result.emplace(name, makeStyle({{"layout", text("inline")}}));
            return result;
        }();

        return darkTheme ? darkRegistry : lightRegistry;
    }
}

std::shared_ptr<StyleObject> UIDefaultStyleRegistry::get(const std::string &type, bool darkTheme)
{
    const auto &reg = buildRegistry(darkTheme);
    const auto found = reg.find(type);
    return found != reg.end() ? found->second : nullptr;
}

bool UIDefaultStyleRegistry::has(const std::string &type, bool darkTheme)
{
    const auto &reg = buildRegistry(darkTheme);
    return reg.find(type) != reg.end();
}

int UIDefaultStyleRegistry::contentHeight(const std::string &type, int size)
{
    if (type == "textarea")
        return 62;
    if (type == "input" || type == "select" || type == "button")
        return 16;
    if (type == "checkbox" || type == "radio" || type == "switch")
        return 16;
    if (type == "progress" || type == "meter")
        return 10;
    if (type == "hr" || type == "separator")
        return 2;
    if (type == "br" || type == "wbr")
        return std::max(8, size);
    return std::max(20, size + 4);
}

bool UIDefaultStyleRegistry::isInline(const std::string &type)
{
    auto style = get(type);
    if (!style)
        return false;
    const auto property = style->properties().find("layout");
    return property != style->properties().end() && property->second.tipo == ValueType::STRING &&
           property->second.texto == "inline";
}

const std::unordered_map<std::string, std::shared_ptr<StyleObject>> &UIDefaultStyleRegistry::all(bool darkTheme)
{
    return buildRegistry(darkTheme);
}

std::shared_ptr<StyleObject> UIDefaultStyles::element(const std::string &type, const UIPreviewSettings &settings,
                                                      const std::shared_ptr<StyleObject> &legacy)
{
    const bool dark = !settings.defaultBackground;
    if (type != "body" && !settings.resetDefaults)
    {
        auto def = UIDefaultStyleRegistry::get(type, dark);
        if (def)
            return def;
    }

    Object source;
    if (type == "body")
    {
        if (settings.defaultBackground)
            source.definir("background", Value::fromString("white"));
        source.definir("color", Value::fromString("black"));
        source.definir("margin", Value::fromNumber(settings.resetDefaults || !settings.defaultMargin ? 0 : 8));
        source.definir("padding", Value::fromNumber(settings.resetDefaults ? 0 : settings.bodyPadding));
        if (legacy)
        {
            bool hasPadding = false;
            for (const auto &name : legacy->order())
                if (name == "fundo" || name == "cor" || name == "fonte" || name == "tamanhoFonte" ||
                    name == "pesoFonte" || name == "gap" || name == "padding" || name.find("padding") == 0)
                {
                    source.definir(name, legacy->properties().at(name));
                    hasPadding |= name.find("padding") == 0;
                }
            if (hasPadding)
                source.definir("margin", Value::fromNumber(0));
        }
        auto body = StyleModule::criarEstilo(&source);
        auto found = UIDefaultStyleRegistry::get("body", dark);
        return !found ? body : StyleRegistry::compose(found, body);
    }
    return StyleModule::criarEstilo(&source);
}

int UIDefaultStyles::contentHeight(const std::string &type, int size)
{
    return UIDefaultStyleRegistry::contentHeight(type, size);
}

bool UIDefaultStyles::isInline(const std::string &type)
{
    return UIDefaultStyleRegistry::isInline(type);
}

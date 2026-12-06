#include "std/style/style_sheet.hpp"
#include "std/style/style_module.hpp"
#include "std/style/style_schema.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_effect_registry.hpp"
#include "std/style/style_renderer.hpp"
#include "std/ui/ui_schema.hpp"
#include "runtime/core/color_value.hpp"
#include "runtime/core/object.hpp"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <cstdlib>
#endif

namespace
{
    void check(bool value, const char *message)
    {
        if (!value)
            throw std::runtime_error(message);
    }
    std::shared_ptr<StyleObject> style(const char *key, Value value)
    {
        Object object;
        object.definir(key, value);
        return StyleModule::criarEstilo(&object);
    }
}
int main()
{
    try
    {
#ifdef _WIN32
        _putenv_s("NO_COLOR", "");
        _putenv_s("JLS_NO_COLOR", "");
#endif
        using Selector = StyleSheet::Selector;
        const auto red = style("color", Value::fromString("red"));
        const auto yellow = style("cor", Value::fromString("yellow"));
        const auto blue = style("color", Value::fromString("blue"));
        const auto white = style("cor", Value::fromString("white"));
        StyleSheet sheet({{Selector::Id, "save", red}, {Selector::Class, "b", yellow}, {Selector::Element, "button", white}, {Selector::Class, "a", blue}});
        check(sheet.resolve("button", "a b", "save")->obterPropriedade("cor").texto == "red", "ID specificity");
        check(sheet.resolve("button", "a b", "")->obterPropriedade("cor").texto == "blue", "class order must follow sheet, not class attribute");
        check(sheet.resolve("button", "b a", "")->obterPropriedade("cor").texto == "blue", "reversing classes changes cascade");
        check(sheet.resolve("button", "a b", "save", white)->obterPropriedade("cor").texto == "white", "inline specificity");
        check(sheet.resolve("button", "", "")->obterPropriedade("cor").texto == "white", "type selector");
        StyleSheet other({{Selector::Element, "button", yellow}});
        check(other.resolve("button", "a b", "save")->obterPropriedade("cor").texto == "yellow", "window isolation");
        check(sheet.resolve("button", "a b", "save")->obterPropriedade("cor").texto == "red", "window isolation changed first sheet");
        check(UIElements::require("btn").canonicalName == "button", "button alias");
        check(UIElements::require("img").voidElement, "void definition");
        check(UIElements::require("table").allowedChildren.count("tr"), "table schema");
        check(UIElements::require("picture").allowedChildren.count("img"), "picture schema");
        check(UIElements::attributeName("fonte") == "src", "attribute font alias is contextual");
        check(UIElements::inputType("senha") == "password", "input PT alias");
        check(UIElements::names().size() > 100, "incomplete element registry");
        const auto inset = style("inset", Value::fromStyleLength(10, StyleUnit::PX));
        check(inset->properties().count("paddingTopo") == 0, "inset incorrectly expanded into padding");
        const auto scrollPadding = style("scrollPadding", Value::fromNumber(4));
        check(scrollPadding->properties().count("paddingTopo") == 0, "scroll padding corrupted box padding");
        check(!StyleSchema::resolve("rotate").nativeSupported, "rotation advertised as native");
        check(!StyleSchema::resolve("transicao").nativeSupported, "transition advertised as native");
        check(StyleSchema::resolve("animacao").canonical == StyleSchema::resolve("animation").canonical, "animation PT/EN mismatch");
        check(StyleSchema::resolve("origemTransformacao").canonical == StyleSchema::resolve("transformOrigin").canonical, "transform origin PT/EN mismatch");
        check(StyleSchema::resolve("filtro").canonical == StyleSchema::resolve("filter").canonical, "filter PT/EN mismatch");
        check(StyleSchema::resolve("cor").canonical == StyleSchema::resolve("color").canonical, "color PT/EN mismatch");
        check(StyleSchema::resolve("cor").aliases.size() == 2, "color property metadata omitted aliases");
        check(StyleSchema::resolve("negrito").canonical == StyleSchema::resolve("bold").canonical, "bold PT/EN mismatch");
        check(StyleSchema::supportsContext(StyleSchema::resolve("bold"), "terminal"), "bold is missing terminal context");
        check(!StyleSchema::supportsContext(StyleSchema::resolve("fontSize"), "terminal"), "fontSize accepted in terminal context");

        ColorValue color;
        check(ColorValue::parseHex("#fff", color) && color.red == 255 && color.green == 255 && color.blue == 255,
              "short white color did not expand exactly");
        check(ColorValue::parseHex("#50fa7b", color) && color.red == 80 && color.green == 250 && color.blue == 123,
              "six digit color parsed incorrectly");
        check(!ColorValue::parseHex("#ggg", color), "invalid hex was accepted as a color");
        check(ColorValue::named("branco", color) && ColorValue::named("white", color), "PT/EN color aliases missing");

        StyleMetadata::Properties visualProperties;
        visualProperties.emplace("cor", Value::fromColor({80, 250, 123, 255}));
        visualProperties.emplace("negrito", Value::fromBoolean(true));
        Value logical = applyStyleMetadata(Value::fromString("API online"),
            std::make_shared<StyleMetadata>(std::vector<std::string>{"negrito", "cor"}, visualProperties));
        TerminalStyleRenderer terminalRenderer;
        check(logical.toString() == "API online", "StyleMetadata changed the logical string value");
        check(logical.toJson() == "\"API online\"", "StyleMetadata leaked into JSON serialization");
        check(terminalRenderer.render(logical) == "\x1b[1;38;2;80;250;123mAPI online\x1b[0m",
              "terminal renderer did not emit color/bold with a reset");
        auto effectMetadata = std::make_shared<StyleMetadata>(std::vector<std::string>{},
            StyleMetadata::Properties{}, StyleMetadata::Contexts{},
            std::vector<StyleEffectMetadata>{{"digitar", {}}});
        Value animated = applyStyleMetadata(Value::fromString("typing"), effectMetadata);
        bool effectRejected = false;
        try { (void)terminalRenderer.render(animated); }
        catch (const std::runtime_error &error)
        {
            effectRejected = std::string(error.what()).find("StyleEffectUnsupportedError") != std::string::npos;
        }
        check(effectRejected, "terminal silently ignored an animation effect without implementing it");
        setTerminalStyleOutputEnabled(false);
        check(terminalRenderer.render(logical) == "API online", "no-color renderer emitted ANSI");
        setTerminalStyleOutputEnabled(true);

        auto effect = StyleEffectRegistry::resolve("typing");
        check(effect && effect->name == "digitar", "effect registry did not resolve English alias");
        check(StyleEffectRegistry::resolve("fade").has_value(), "fade effect is not registered");
        check(StyleEffectRegistry::resolve("piscar").has_value(), "blink effect is not registered");

        auto uiProperties = std::make_shared<Object>();
        uiProperties->definir("tamanhoFonte", Value::fromStyleLength(20, StyleUnit::PX));
        auto universalProperties = std::make_shared<Object>();
        universalProperties->definir("ui", Value::fromOwnedObject(uiProperties));
        const auto uiMetadata = StyleMetadata::fromObject(universalProperties.get());
        const auto uiStyle = uiMetadata->toUIStyle();
        check(uiStyle->properties().count("tamanhoFonte") == 1, "UI context was not adapted to UI StyleObject");

        std::cout << "UI_STYLE_SHEET_OK: cascade, schemas, colors, metadata, terminal renderer, UI adapter, effects\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

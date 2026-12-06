#include "runtime/core/object.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_module.hpp"
#include "std/style/style_schema.hpp"
#include "std/style/style_web.hpp"
#include "std/ui/ui_schema.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
unsigned checks = 0;
void check(bool passed, const char *message) {
  if (!passed)
    throw std::runtime_error(message);
  ++checks;
}
Value text(const std::string &value) { return Value::fromString(value); }
std::shared_ptr<StyleObject> style(const std::string &key, Value value) {
  Object source;
  source.definir(key, value);
  return StyleModule::criarEstilo(&source);
}
template <class Callback> void denied(Callback callback) {
  try {
    callback();
  } catch (const std::exception &) {
    ++checks;
    return;
  }
  throw std::runtime_error("Unsafe/invalid CSS was accepted");
}
} // namespace
int main() {
  try {
    const auto red = style("color", text("red"));
    const auto blue = style("cor", text("blue"));
    StyleRegistry::reset();
    StyleRegistry::setClass("a", red);
    StyleRegistry::setClass("b", blue);
    check(StyleRegistry::resolve("button", "a b", "")
                  ->obterPropriedade("cor")
                  .texto == "blue",
          "Registry source order");
    check(StyleRegistry::resolve("button", "b a", "")
                  ->obterPropriedade("cor")
                  .texto == "blue",
          "Class attribute order changed cascade");
    const auto snapshot = StyleRegistry::snapshot();
    StyleRegistry::setClass("b", red);
    check(StyleSheet(snapshot.rules)
                  .resolve("button", "b", "")
                  ->obterPropriedade("cor")
                  .texto == "blue",
          "Snapshot changed after registration");
    StyleRegistry::reset();
    check(snapshot.rules.size() == 2, "Snapshot changed after reset");
    using Selector = StyleSheet::Selector;
    StyleSheet states({{Selector::Class, "save", red},
                       {Selector::Class, "save", blue, "hover"}});
    check(states.resolve("button", "save", "")->obterPropriedade("cor").texto ==
              "red",
          "Inactive pseudo applied");
    check(states.resolve("button", "save", "", nullptr, {"hover"})
                  ->obterPropriedade("cor")
                  .texto == "blue",
          "Hover pseudo did not apply");
    check(states.resolve("button", "save", "", red, {"hover"})
                  ->obterPropriedade("cor")
                  .texto == "red",
          "Pseudo outranked inline");
    StyleSheet specificity({{Selector::Id, "save", red},
                            {Selector::Class, "save", blue, "hover"}});
    check(specificity.resolve("button", "save", "save", nullptr, {"hover"})
                  ->obterPropriedade("cor")
                  .texto == "red",
          "Class pseudo outranked ID");
    const auto css = StyleWeb::sheet(states);
    check(css.find(".save:hover{") != std::string::npos,
          "Pseudo selector not emitted");
    check(StyleWeb::sheet(StyleSheet({{Selector::Element, "row", red}}))
                  .find("[data-jls-tag=\"row\"]") != std::string::npos,
          "Synthetic row selector lost");
    check(StyleWeb::sheet(StyleSheet({{Selector::Element, "root", red}}))
                  .find("body{") == 0,
          "Root did not map to body");
    check(StyleWeb::sheet(StyleSheet({{Selector::Element, "link", red}}))
                  .find("a:where([data-jls-tag=\"link\"])") == 0,
          "Link type selector did not match its DOM element");
    check(StyleWeb::sheet(StyleSheet({{Selector::Element, "card", red}}))
                  .find("div:where([data-jls-tag=\"card\"])") == 0,
          "Custom tag changed CSS type specificity");
    check(StyleSchema::resolve("border-radius").canonical == "raio",
          "CSS kebab alias missing");
    check(StyleSchema::resolve("filtro").canonical == "filter",
          "PT filter alias missing");
    const auto discovery = StyleSchema::propertiesForContext("ui");
    check(std::any_of(discovery.begin(), discovery.end(),
                      [](const auto &p) { return p.name == "animation"; }),
          "Additional CSS absent in discovery");
    check(StyleWeb::declarations(*style(
              "width", Value::fromStyleLength(90, StyleUnit::PERCENT))) ==
              "width:90%;",
          "Percentage changed");
    check(StyleWeb::declarations(
              *style("fontSize", Value::fromStyleLength(2, StyleUnit::REM))) ==
              "font-size:2rem;",
          "REM changed");
    check(StyleWeb::declarations(
              *style("height", Value::fromStyleLength(80, StyleUnit::VH))) ==
              "height:80vh;",
          "VH changed");
    check(StyleWeb::declarations(*style("color", text("branco"))) ==
              "color:#ffffff;",
          "Portuguese color not translated");
    check(StyleWeb::declarations(*style("display", text("bloco"))) ==
              "display:block;",
          "Portuguese display not translated");
    check(StyleWeb::declarations(
              *style("background",
                     text("linear-gradient(120deg,#101010,#402080)")))
                  .find("linear-gradient(") != std::string::npos,
          "Gradient lost");
    check(StyleWeb::declarations(*style("border", text("1px solid #303040")))
                  .find("border:1px solid #303040;") != std::string::npos,
          "CSS border shorthand rejected");
    check(StyleWeb::declarations(
              *style("boxShadow", text("0 12px 30px rgba(0,0,0,0.2)")))
                  .find("box-shadow:") == 0,
          "CSS shadow string rejected");
    auto transition = std::make_shared<Object>();
    transition->definir("property", text("fundo"));
    transition->definir("duration", Value::fromNumber(200));
    transition->definir("delay", Value::fromDuration(50));
    check(StyleWeb::declarations(
              *style("transition", Value::fromOwnedObject(transition))) ==
              "transition:background 200ms ease 50ms;",
          "Structured transition lost units/alias");
    auto transform =
        StyleRegistry::compose(style("transform", text("translateX(3px)")),
                               style("scale", Value::fromNumber(1.1)));
    const auto transformCss = StyleWeb::declarations(*transform);
    check(transformCss.find("translateX(3px) scale(1.1)") != std::string::npos,
          "Raw transform lost when composing alias");
    for (const auto &payload :
         {"serif;display:none", "url(file:///secret)",
          "u\\72l(https://example.test)", "uRl (https://example.test)",
          "image-set('https://example.test')", "serif</style>", "var(--bad",
          "'unclosed"})
      denied(
          [&] { StyleWeb::declarations(*style("fontFamily", text(payload))); });
    denied([&] {
      StyleWeb::declarations(*style(
          "flex", Value::fromNumber(std::numeric_limits<double>::infinity())));
    });
    denied([&] { StyleWeb::rules(*red, "#safe{}body"); });
    denied([&] {
      StyleWeb::sheet(StyleSheet({{Selector::Class, "bad}body", red}}));
    });
    auto frame = std::make_shared<Object>();
    frame->definir("opacity", Value::fromNumber(0.5));
    auto steps = std::make_shared<Object>();
    steps->definir("10.5%", Value::fromOwnedObject(frame));
    auto keyframes = std::make_shared<Object>();
    keyframes->definir("appear", Value::fromOwnedObject(steps));
    const auto animation =
        style("keyframes", Value::fromOwnedObject(keyframes));
    check(StyleWeb::rules(*animation, "body").find("10.5%{opacity:0.5;}") !=
              std::string::npos,
          "Fractional keyframe position lost");
    steps->definir("100.5%", Value::fromOwnedObject(frame));
    denied([&] { StyleWeb::rules(*animation, "body"); });
    auto terminal = std::make_shared<StyleMetadata>(
        std::vector<std::string>{}, StyleMetadata::Properties{},
        StyleMetadata::Contexts{},
        std::vector<StyleEffectMetadata>{{"digitar", {}}});
    const auto metadata =
        std::make_shared<StyleMetadata>(
            std::vector<std::string>{}, StyleMetadata::Properties{},
            StyleMetadata::Contexts{{"terminal", terminal}})
            ->toUIStyle();
    check(StyleWeb::declarations(*metadata).find("animation:") ==
              std::string::npos,
          "Terminal effect leaked into UI");
    check(StyleWeb::base().find("prefers-reduced-motion") != std::string::npos,
          "Reduced motion preference absent");
    check(UIElements::attribute("radio", "name") ==
              UIElements::AttributeKind::Text,
          "Named radio group rejected");
    check(UIElements::validAttributeValue(
              UIElements::AttributeKind::Dimension,
              Value::fromStyleLength(3, StyleUnit::REM)),
          "Shared attribute validator rejected dimension");
    check(!UIElements::validAttributeValue(
              UIElements::AttributeKind::Dimension,
              Value::fromStyleLength(3, StyleUnit::DEG)),
          "Shared attribute validator accepted angle");
    std::cout << checks
              << " UI web style checks passed: aliases, cascade, snapshots, "
                 "CSS, states, keyframes and injection guards.\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}

#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_module.hpp"
#include "std/ui/ui_document.hpp"
#include "std/ui/ui_web_document.hpp"
#include <iostream>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
  ++checks;
}
auto element(const std::string &type, const std::string &text = "",
             std::unordered_map<std::string, Value> attrs = {},
             std::vector<std::shared_ptr<UIElement>> children = {}) {
  return std::make_shared<UIElement>(type, text, std::move(attrs),
                                     std::move(children));
}
std::string message(const UIWeb::Document &doc, const std::string &key,
                    const std::string &event,
                    const Value &value = Value::fromString("ação <script>"),
                    bool checked = false) {
  Object o;
  o.definir("kind", Value::fromString("event"));
  o.definir("token", Value::fromString(doc.token));
  o.definir("node", Value::fromString(key));
  o.definir("event", Value::fromString(event));
  o.definir("value", value);
  o.definir("checked", Value::fromBoolean(checked));
  o.definir("key", Value::fromString("Enter"));
  o.definir("keyCode", Value::fromNumber(13));
  return Value::fromObject(&o).toJson();
}
template <class F> void denied(F action) {
  try {
    action();
  } catch (const std::exception &) {
    ++checks;
    return;
  }
  throw std::runtime_error("Unsafe document accepted");
}
} // namespace
int main() {
  try {
    auto input = element(
        "input", "",
        {{"id", Value::fromString("nome")},
         {"placeholder", Value::fromString("<img src=x onerror=alert(1)>")}});
    auto button = element("button", "Olá </script><script>bad()</script>",
                          {{"id", Value::fromString("go")}});
    int calls = 0;
    button->events["click"] = [&](const Value &) { ++calls; };
    UIWindowSpec spec;
    spec.root =
        element("root", "", {}, {element("main", "", {}, {input, button})});
    const std::string session(48, 'a');
    const auto doc = UIWeb::build(spec, session);
    check(calls == 0, "Construction executed callback");
    check(doc.html.find("Olá </script>") == std::string::npos,
          "Script terminator not escaped");
    check(doc.html.find("\\u003c/script\\u003e") != std::string::npos,
          "Model text was not JSON escaped");
    check(doc.html.find("default-src 'none'") != std::string::npos,
          "CSP missing");
    check(doc.html.find("nonce-" + session) != std::string::npos,
          "Session script nonce missing");
    std::string buttonKey, inputKey;
    for (const auto &[key, node] : doc.nodes) {
      if (node == button)
        buttonKey = key;
      if (node == input)
        inputKey = key;
    }
    check(!buttonKey.empty() && !inputKey.empty(),
          "Bindings do not retain original nodes");
    auto valid = message(doc, buttonKey, "click");
    auto event = UIWeb::parseMessage(doc, doc.url, valid);
    check(bool(event), "Valid registered event rejected");
    check(!UIWeb::parseMessage(doc, "https://external.invalid", valid),
          "External origin accepted");
    check(!UIWeb::parseMessage(doc, doc.url, "{}"), "Wrong shape accepted");
    check(!UIWeb::parseMessage(doc, doc.url, std::string(70000, 'x')),
          "Oversize message accepted");
    check(
        !UIWeb::parseMessage(doc, doc.url, message(doc, buttonKey, "keydown")),
        "Unregistered event accepted");
    auto old = doc;
    const auto revised = UIWeb::build(spec, session);
    check(doc.token != revised.token, "Revision was reused");
    const auto sameBindings = UIWeb::build(spec, session, &doc);
    check(sameBindings.token == doc.token,
          "Text/style update invalidates queued input events");
    check(!UIWeb::parseMessage(revised, revised.url, valid),
          "Old revision accepted");
    auto sync =
        UIWeb::parseMessage(doc, doc.url, message(doc, inputKey, "input"));
    check(bool(sync), "Input sync requires a callback");
    auto payload = UIWeb::eventValue(doc, *sync);
    check(payload.objeto->obter("id").texto == "nome", "Event id lost");
    check(input->attributes.at("value").texto == "ação <script>",
          "Input state not synchronized to original");
    button->attributes["disabled"] = Value::fromBoolean(true);
    check(!UIWeb::parseMessage(doc, doc.url, valid), "Disabled event accepted");
    button->attributes.erase("disabled");
    spec.root = element("root", "", {}, {element("script", "alert(1)")});
    denied([&] { UIWeb::build(spec, session); });
    spec.root = element(
        "root", "", {},
        {element("img", "",
                 {{"src",
                   Value::fromString("https://external.invalid/image.png")}})});
    denied([&] { UIWeb::build(spec, session); });
    Object styled;
    styled.definir("cor", Value::fromString("#ff0000"));
    auto metadata = StyleMetadata::fromObject(&styled);
    button->textStyle = metadata;
    spec.root = element("root", "", {}, {button});
    const auto cloned = UIDocument::create(spec.root);
    check(cloned.body->children[0]->textStyle == metadata,
          "Clone lost text presentation");
    const auto styledDoc = UIWeb::build(spec, session);
    check(styledDoc.treeJson.find("color:#ff0000") != std::string::npos,
          "Text presentation not serialized");

    auto one =
        element("option", "Primeiro", {{"value", Value::fromString("first")}});
    auto two =
        element("option", "Segundo", {{"value", Value::fromString("second")}});
    auto single = element("select", "", {{"id", Value::fromString("single")}},
                          {one, two});
    auto multi =
        element("select", "",
                {{"id", Value::fromString("multi")},
                 {"multiple", Value::fromBoolean(true)}},
                {element("option", "A", {{"value", Value::fromString("a")}}),
                 element("option", "B", {{"value", Value::fromString("b")}})});
    auto radioA = element("radio", "A",
                          {{"name", Value::fromString("same")},
                           {"checked", Value::fromBoolean(true)}});
    auto radioB = element("radio", "B", {{"name", Value::fromString("same")}});
    auto otherForm = element("radio", "Other",
                             {{"name", Value::fromString("same")},
                              {"checked", Value::fromBoolean(true)}});
    spec.root =
        element("root", "", {},
                {single, multi, element("form", "", {}, {radioA, radioB}),
                 element("form", "", {}, {otherForm})});
    const auto controls = UIWeb::build(spec, session);
    auto binding = [&](const auto &wanted) {
      for (const auto &[key, node] : controls.nodes)
        if (node == wanted)
          return key;
      throw std::runtime_error("Missing test binding");
    };
    auto selected =
        UIWeb::parseMessage(controls, controls.url,
                            message(controls, binding(single), "change",
                                    Value::fromString("second")));
    check(bool(selected), "Valid single select change rejected");
    UIWeb::eventValue(controls, *selected);
    check(two->attributes.at("selected").booleano &&
              !one->attributes.at("selected").booleano,
          "Single select state did not reach options");
    check(!UIWeb::parseMessage(controls, controls.url,
                               message(controls, binding(single), "change",
                                       Value::fromString("forged"))),
          "Unknown single selection accepted");
    auto values = Value::fromOwnedLista(std::make_shared<List>());
    values.lista->adicionar(Value::fromString("a"));
    values.lista->adicionar(Value::fromString("b"));
    check(!UIWeb::parseMessage(
              controls, controls.url,
              message(controls, binding(single), "change", values)),
          "Array accepted by single select");
    check(!UIWeb::parseMessage(controls, controls.url,
                               message(controls, binding(multi), "change",
                                       Value::fromString("a"))),
          "Scalar accepted by multiple select");
    auto multiple = UIWeb::parseMessage(
        controls, controls.url,
        message(controls, binding(multi), "change", values));
    check(bool(multiple) && multiple->multiple,
          "Valid multiple select change rejected");
    const auto multipleEvent = UIWeb::eventValue(controls, *multiple);
    check(multipleEvent.objeto->obter("value").lista->valores.size() == 2,
          "Multiple event value was not a list");
    check(multi->children[0]->attributes.at("selected").booleano &&
              multi->children[1]->attributes.at("selected").booleano,
          "Multiple options were not synchronized");
    values.lista->adicionar(Value::fromString("forged"));
    check(!UIWeb::parseMessage(
              controls, controls.url,
              message(controls, binding(multi), "change", values)),
          "Forged multiple selection accepted");
    auto toggled =
        UIWeb::parseMessage(controls, controls.url,
                            message(controls, binding(radioB), "change",
                                    Value::fromString("on"), true));
    check(bool(toggled), "Radio change rejected");
    UIWeb::eventValue(controls, *toggled);
    check(!radioA->attributes.at("checked").booleano &&
              radioB->attributes.at("checked").booleano,
          "Radio group failed to clear previous selection");
    check(otherForm->attributes.at("checked").booleano,
          "Radio group leaked into another form");
    const auto oldSelection = message(controls, binding(single), "change",
                                      Value::fromString("first"));
    spec.root = element(
        "root", "", {},
        {element("select", "", {{"id", Value::fromString("replacement")}},
                 {element("option", "First",
                          {{"value", Value::fromString("first")}})})});
    const auto replacement = UIWeb::build(spec, session, &controls);
    check(replacement.token != controls.token,
          "Replacing controls reused event epoch");
    check(!UIWeb::parseMessage(replacement, replacement.url, oldSelection),
          "Event from replaced tree accepted");
    std::cout << checks
              << " UI web document checks passed: escaping, origin, revision, "
                 "state and capabilities.\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}

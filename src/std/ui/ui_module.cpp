#include "std/ui/ui_module.hpp"
#include "runtime/core/call_arguments.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "std/style/style_module.hpp"
#include "std/style/style_object.hpp"
#include "std/style/style_sheet.hpp"
#include "std/ui/ui_document.hpp"
#include "std/ui/ui_renderer.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/ui/ui_web_document.hpp"
#include "std/ui/ui_dist_session.hpp"

namespace UIWeb {
thread_local std::filesystem::path distOutput;
thread_local bool distCaptured = false;
thread_local std::filesystem::path distSourceRoot;
thread_local std::map<std::string,std::string> distSources;
}
#include "runtime/files/file_service.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <unordered_set>

namespace {
class UIWindow final : public NativeObject {
public:
  UIWindow() : NativeObject("ui-window") { spec.title = "JLScript"; }
  bool possuiMetodo(const std::string &name) const override {
    return name == "titulo" || name == "title" || name == "nome" ||
           name == "name" || name == "dispositivo" || name == "device" ||
           name == "orientacao" || name == "orientation" || name == "icone" ||
           name == "icon" || name == "informacoes" || name == "info" ||
           name == "ui" || name == "style" || name == "abrir" ||
           name == "open" || name == "motor" || name == "backend" ||
           name == "fechar" || name == "close" || name == "atualizar" ||
           name == "update" || name == "texto" || name == "text" ||
           name == "valor" || name == "value" || name == "atributo" ||
           name == "setAttribute" || name == "obter" || name == "get" || name == "wind" || name == "exportHtml" || name == "exportarHtml";
  }
  Value executarMetodo(const std::string &name,
                       const std::vector<Value> &args) override {
    if (name == "wind") {
      if (args.size()!=1 || args[0].tipo!=ValueType::BOOLEAN) throw std::runtime_error("wind exige booleano");
      spec.utilityStyles=args[0].booleano;publish();return Value::null();
    }
    if (name == "exportHtml" || name == "exportarHtml") {
      if (args.size()!=1 || args[0].tipo!=ValueType::STRING || !spec.root) throw std::runtime_error("exportHtml exige caminho e interface definida");
      auto copy=spec;copy.registry=StyleRegistry::snapshot();
      if (!UIWeb::distOutput.empty()) {
        if(UIWeb::distCaptured) throw std::runtime_error("DIST: apenas uma janela por projeto nesta versao");
        UIWeb::writeDistribution(copy,UIWeb::distOutput.u8string()); UIWeb::distCaptured=true;
        return Value::fromString("dist/index.html");
      }
      auto file=args[0].texto;
      auto service=jls::files::FileService::local();
      if (service.exists(file)) throw std::runtime_error("exportHtml: arquivo ja existe; escolha um novo caminho");
      auto html=UIWeb::staticHtml(copy);
      // No overwrite of pre-existing files; create parent explicitly via #fs.
      if (!service.create(file)) throw std::runtime_error("exportHtml: nao foi possivel criar o arquivo");
      try {service.atomicWrite(file,html);} catch (...) {try {service.remove(file);} catch (...) {} throw;}
      return Value::fromString(file);
    }
    if (name == "motor" || name == "backend") {
      if (args.empty())
        return Value::fromString(spec.backend == UIBackend::Web     ? "web"
                                 : spec.backend == UIBackend::Win32 ? "win32"
                                                                    : "auto");
      if (opened)
        throw std::runtime_error(
            "UIWindowError: nao altere o backend de uma janela aberta.");
      if (args.size() != 1 || args[0].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: backend()/motor() exige auto, web ou win32.");
      const auto &requested = args[0].texto;
      if (requested == "auto" || requested == "automatico")
        spec.backend = UIBackend::Auto;
      else if (requested == "web" || requested == "webview2")
        spec.backend = UIBackend::Web;
      else if (requested == "win32" || requested == "nativo" ||
               requested == "native")
        spec.backend = UIBackend::Win32;
      else
        throw std::runtime_error(
            "UIWindowError: backend desconhecido; use auto, web ou win32.");
      return Value::null();
    }
    if (name == "fechar" || name == "close") {
      if (!args.empty())
        throw std::runtime_error(
            "UIWindowError: close()/fechar() nao recebe argumentos.");
      if (renderer)
        renderer->close();
      return Value::null();
    }
    if (name == "atualizar" || name == "update") {
      if (!args.empty())
        throw std::runtime_error(
            "UIWindowError: update()/atualizar() nao recebe argumentos.");
      publish();
      return Value::null();
    }
    if (name == "obter" || name == "get") {
      if (args.size() != 1 || args[0].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: get()/obter() exige o id do elemento.");
      const auto element = find(args[0].texto);
      auto result = std::make_shared<Object>();
      for (const auto &attribute : element->attributes)
        result->definir(attribute.first, snapshotValue(attribute.second));
      result->definir("text", Value::fromString(element->text));
      result->definir("texto", Value::fromString(element->text));
      result->definir("elementType", Value::fromString(element->elementType));
      if (choice(*element))
        result->definir("checked",
                        Value::fromBoolean(flag(*element, "checked")));
      if (element->elementType == "select")
        result->definir("value", selectValue(*element));
      else if ((element->elementType == "input" ||
                element->elementType == "textarea") &&
               !element->attributes.count("value"))
        result->definir("value",
                        Value::fromString(element->elementType == "textarea"
                                              ? element->text
                                              : ""));
      return Value::fromOwnedObject(result);
    }
    if (name == "texto" || name == "text") {
      if ((args.size() != 1 && args.size() != 2) ||
          args[0].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: text()/texto() exige id e texto opcional.");
      const auto element = find(args[0].texto);
      if (!UIElements::require(element->elementType).allowsText)
        throw std::runtime_error(
            "UIElementError: este elemento nao aceita conteudo textual.");
      if (args.size() == 1)
        return Value::fromString(element->text);
      if (args[1].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: text()/texto() exige conteudo STRING.");
      element->text = args[1].texto;
      element->textStyle = args[1].style;
      // This operation follows DOM textContent: replacing the content
      // removes descendants, instead of leaving stale child handlers.
      element->children.clear();
      publish();
      return Value::null();
    }
    if (name == "valor" || name == "value") {
      if ((args.size() != 1 && args.size() != 2) ||
          args[0].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: value()/valor() exige id e valor opcional.");
      const auto element = find(args[0].texto);
      if (element->elementType == "select") {
        if (args.size() == 1)
          return selectValue(*element);
        assignSelectValue(*element, args[1]);
      } else if (choice(*element)) {
        if (args.size() == 1)
          return Value::fromBoolean(flag(*element, "checked"));
        if (args[1].tipo != ValueType::BOOLEAN)
          throw std::runtime_error("UIAttributeError: valor de "
                                   "checkbox/radio/switch exige BOOLEAN.");
        setAttribute(*element, "checked", args[1]);
      } else {
        UIElements::attribute(element->elementType, "value");
        if (args.size() == 1) {
          const auto found = element->attributes.find("value");
          return found == element->attributes.end()
                     ? Value::fromString(element->elementType == "textarea"
                                             ? element->text
                                             : "")
                     : found->second;
        }
        setAttribute(*element, "value", args[1]);
      }
      publish();
      return Value::null();
    }
    if (name == "atributo" || name == "setAttribute") {
      if (args.size() != 3 || args[0].tipo != ValueType::STRING ||
          args[1].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: setAttribute()/atributo() exige id, nome e valor.");
      const auto element = find(args[0].texto);
      setAttribute(*element, args[1].texto, args[2]);
      publish();
      return Value::null();
    }
    if (name == "titulo" || name == "title") {
      if (args.size() != 1 || args[0].tipo != ValueType::STRING ||
          args[0].texto.empty())
        throw std::runtime_error(
            "UIWindowError: titulo() exige um texto não vazio.");
      spec.title = args[0].texto;
      publish();
      return Value::null();
    }
    if (name == "nome" || name == "name") {
      if (args.size() != 1 || args[0].tipo != ValueType::STRING ||
          args[0].texto.empty())
        throw std::runtime_error(
            "UIWindowError: nome()/name() exige um texto não vazio.");
      spec.applicationName = args[0].texto;
      publish();
      return Value::null();
    }
    if (name == "dispositivo" || name == "device") {
      if (args.size() != 1 || args[0].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: dispositivo()/device() exige texto.");
      spec.device = UIDevices::parseDevice(args[0].texto);
      if (args[0].texto == "iphone")
        spec.platform = UIPlatform::Ios;
      if (!configuringDevice)
        publish();
      return Value::null();
    }
    if (name == "orientacao" || name == "orientation") {
      if (args.size() != 1 || args[0].tipo != ValueType::STRING)
        throw std::runtime_error(
            "UIWindowError: orientacao()/orientation() exige texto.");
      spec.orientation = UIDevices::parseOrientation(args[0].texto);
      publish();
      return Value::null();
    }
    if (name == "icone" || name == "icon") {
      if (args.size() != 1 || args[0].tipo != ValueType::STRING ||
          args[0].texto.empty())
        throw std::runtime_error(
            "UIWindowError: icone()/icon() exige um caminho não vazio.");
      spec.iconPath = args[0].texto;
      publish();
      return Value::null();
    }
    if (name == "informacoes" || name == "info") {
      if (!args.empty())
        throw std::runtime_error(
            "UIWindowError: informacoes()/info() não recebe argumentos.");
      const DevicePreset selected = UIDevices::preset(spec.device);
      auto result = std::make_shared<Object>();
      const bool english = name == "info";
      result->definir(english ? "name" : "nome",
                      Value::fromString(spec.applicationName));
      result->definir(english ? "device" : "dispositivo",
                      Value::fromString(UIDevices::name(spec.device)));
      result->definir(
          english ? "platform" : "plataforma",
          Value::fromString(UIDevices::platformName(spec.platform)));
      result->definir(english ? "development" : "desenvolvimento",
                      Value::fromBoolean(UIDevices::developmentMode()));
      result->definir(
          english ? "orientation" : "orientacao",
          Value::fromString(UIDevices::orientationName(spec.orientation)));
      result->definir(
          english ? "width" : "largura",
          Value::fromNumber(spec.viewportWidth.value_or(selected.width)));
      result->definir(
          english ? "height" : "altura",
          Value::fromNumber(spec.viewportHeight.value_or(selected.height)));
      result->definir(english ? "backend" : "motor",
                      Value::fromString(spec.backend == UIBackend::Web ? "web"
                                        : spec.backend == UIBackend::Win32
                                            ? "win32"
                                            : "auto"));
      result->definir(english ? "open" : "aberta", Value::fromBoolean(opened));
      return Value::fromOwnedObject(result);
    }
    if (name == "ui") {
      if (args.size() != 1 || args[0].tipo != ValueType::NATIVE_OBJECT)
        throw std::runtime_error(
            "UIElementError: ui() exige uma árvore div { ... }.");
      auto root = std::dynamic_pointer_cast<UIElement>(args[0].nativo);
      if (!root || root->elementType != "root")
        throw std::runtime_error(
            "UIElementError: ui() exige uma árvore div { ... }.");
      UIDocument::create(root); // Validate body structure even before opening.
      spec.root = std::move(root);
      spec.service = spec.root->service;
      publish();
      return Value::null();
    }
    if (name == "style") {
      if (args.size() != 1)
        throw std::runtime_error(
            "UIStyleError: style() exige um objeto de estilo.");
      if (args[0].tipo == ValueType::NATIVE_OBJECT)
        if (auto sheet =
                std::dynamic_pointer_cast<StyleSheet>(args[0].nativo)) {
          spec.sheet = std::move(sheet);
          publish();
          return Value::null();
        }
      std::shared_ptr<StyleObject> normalized;
      if (args[0].tipo == ValueType::OBJECT && args[0].objeto)
        normalized = StyleModule::criarEstilo(args[0].objeto);
      else if (args[0].tipo == ValueType::NATIVE_OBJECT)
        normalized = std::dynamic_pointer_cast<StyleObject>(args[0].nativo);
      if (!normalized || normalized->kind() != StyleObject::Kind::Style)
        throw std::runtime_error(
            "UIStyleError: style() exige um objeto de estilo, não um tema.");
      spec.style = std::move(normalized);
      publish();
      return Value::null();
    }
    if (name == "abrir" || name == "open") {
      spec.development = UIDevices::developmentMode();
      if (!args.empty())
        throw std::runtime_error(
            "UIWindowError: abrir() não recebe argumentos.");
      if (!spec.root)
        throw std::runtime_error(
            "UIWindowError: defina a interface com ui() antes de abrir().");
      if (opened)
        throw std::runtime_error("UIWindowError: esta janela já está aberta.");
      const UIPreviewOverride override = UIDevices::previewOverride();
      if (override.enabled) {
        spec.preview = true;
        if (override.device)
          spec.device = *override.device;
        if (override.platform)
          spec.platform = *override.platform;
        if (override.orientation)
          spec.orientation = *override.orientation;
        if (override.width)
          spec.viewportWidth = *override.width;
        if (override.height)
          spec.viewportHeight = *override.height;
      }
      if (spec.title == "JLScript" && !spec.applicationName.empty())
        spec.title = spec.applicationName;
      // Freeze global rules for this window; local sheet/direct style
      // updates cannot pick up rules intended for another window.
      spec.registry = StyleRegistry::snapshot();
      if (!UIWeb::distOutput.empty()) {
        if(UIWeb::distCaptured) throw std::runtime_error("DIST: apenas uma janela por projeto nesta versao");
        UIWeb::writeDistribution(spec,UIWeb::distOutput.u8string()); UIWeb::distCaptured=true;
        return Value::null();
      }
      renderer = UIRenderer::create(spec.backend);
      opened = true;
      try {
        renderer->open(spec);
      } catch (...) {
        opened = false;
        renderer.reset();
        throw;
      }
      opened = false;
      renderer.reset();
      return Value::null();
    }
    return NativeObject::executarMetodo(name, args);
  }
  Value executarMetodoNomeado(const std::string &name,
                              const CallArguments &arguments) override {
    if (name != "dispositivo" && name != "device")
      return NativeObject::executarMetodoNomeado(name, arguments);
    if (arguments.positional.size() != 1 ||
        arguments.positional[0].tipo != ValueType::STRING)
      throw std::runtime_error(
          "UIWindowError: dispositivo()/device() exige o tipo do dispositivo.");
    for (const auto &item : arguments.named)
      if (item.first != "sistema" && item.first != "system" &&
          item.first != "largura" && item.first != "width" &&
          item.first != "altura" && item.first != "height")
        throw std::runtime_error(
            "ArgumentError: argumento nomeado desconhecido '" + item.first +
            "'.");
    struct DeviceGuard {
      bool &value;
      explicit DeviceGuard(bool &target) : value(target) { value = true; }
      ~DeviceGuard() { value = false; }
    } deviceGuard(configuringDevice);
    executarMetodo(name, arguments.positional);
    const auto named = [&](const std::string &pt,
                           const std::string &en) -> const Value * {
      const auto first = arguments.named.find(pt);
      if (first != arguments.named.end() && arguments.named.count(en))
        throw std::runtime_error("ArgumentError: aliases duplicados de '" + en +
                                 "'.");
      if (first != arguments.named.end())
        return &first->second;
      const auto second = arguments.named.find(en);
      return second == arguments.named.end() ? nullptr : &second->second;
    };
    if (const Value *system = named("sistema", "system")) {
      if (system->tipo != ValueType::STRING)
        throw std::runtime_error("UIWindowError: sistema/system exige texto.");
      spec.platform = UIDevices::parsePlatform(system->texto);
    }
    if (const Value *width = named("largura", "width"))
      spec.viewportWidth = UIDevices::lengthPixels(*width, "largura/width");
    if (const Value *height = named("altura", "height"))
      spec.viewportHeight = UIDevices::lengthPixels(*height, "altura/height");
    publish();
    return Value::null();
  }
  std::string representar() const override {
    return "[UI Window: " + spec.title + "]";
  }

private:
  UIWindowSpec spec;
  std::unique_ptr<UIRenderer> renderer;
  bool opened = false;
  bool configuringDevice = false;

  void publish() {
    if (opened && renderer)
      renderer->update(spec);
  }
  std::shared_ptr<UIElement> find(const std::string &id) const {
    if (id.empty() || !spec.root)
      throw std::runtime_error(
          "UIIdError: id vazio ou interface ainda nao definida.");
    const auto visit = [&](const auto &self,
                           const std::shared_ptr<UIElement> &node)
        -> std::shared_ptr<UIElement> {
      const auto own = node->attributes.find("id");
      if (own != node->attributes.end() && own->second.texto == id)
        return node;
      for (const auto &child : node->children)
        if (auto result = self(self, child))
          return result;
      return {};
    };
    auto result = visit(visit, spec.root);
    if (!result)
      throw std::runtime_error("UIIdError: elemento nao encontrado: " + id);
    return result;
  }
  static Value snapshotValue(const Value &value) {
    if (value.tipo != ValueType::LISTA || !value.lista)
      return value;
    auto result = std::make_shared<List>();
    for (const auto &item : value.lista->valores)
      result->adicionar(item);
    return Value::fromOwnedLista(result);
  }
  static bool flag(const UIElement &element, const std::string &name) {
    const auto found = element.attributes.find(name);
    return found != element.attributes.end() &&
           found->second.tipo == ValueType::BOOLEAN && found->second.booleano;
  }
  static bool radio(const UIElement &element) {
    const auto type = element.attributes.find("type");
    return element.elementType == "radio" ||
           (element.elementType == "input" &&
            type != element.attributes.end() && type->second.texto == "radio");
  }
  static bool choice(const UIElement &element) {
    const auto type = element.attributes.find("type");
    return element.elementType == "checkbox" ||
           element.elementType == "radio" || element.elementType == "switch" ||
           (element.elementType == "input" &&
            type != element.attributes.end() &&
            (type->second.texto == "checkbox" ||
             type->second.texto == "radio"));
  }
  static std::vector<std::shared_ptr<UIElement>>
  options(const UIElement &select) {
    std::vector<std::shared_ptr<UIElement>> result;
    const auto collect = [&](const auto &self, const UIElement &node) -> void {
      for (const auto &child : node.children) {
        if (child->elementType == "option")
          result.push_back(child);
        else if (child->elementType == "optgroup")
          self(self, *child);
      }
    };
    collect(collect, select);
    return result;
  }
  static std::string optionValue(const UIElement &option) {
    const auto found = option.attributes.find("value");
    return found == option.attributes.end() ? option.text
                                            : found->second.toString();
  }
  static Value selectValue(const UIElement &select) {
    const auto values = options(select);
    if (flag(select, "multiple")) {
      auto result = std::make_shared<List>();
      for (const auto &option : values)
        if (flag(*option, "selected"))
          result->adicionar(Value::fromString(optionValue(*option)));
      return Value::fromOwnedLista(result);
    }
    // HTML single select takes the last explicit selection, or its first
    // option.
    std::string selected = values.empty() ? "" : optionValue(*values.front());
    for (const auto &option : values)
      if (flag(*option, "selected"))
        selected = optionValue(*option);
    return Value::fromString(selected);
  }
  static void assignSelectValue(UIElement &select, const Value &value) {
    std::unordered_set<std::string> wanted;
    const bool multiple = flag(select, "multiple");
    if (multiple) {
      if (value.tipo != ValueType::LISTA || !value.lista)
        throw std::runtime_error(
            "UIAttributeError: select multiple exige LISTA de valores.");
      for (const auto &item : value.lista->valores) {
        if (!UIElements::validAttributeValue(UIElements::AttributeKind::Scalar,
                                             item))
          throw std::runtime_error("UIAttributeError: valores de select devem "
                                   "ser texto ou numero finito.");
        wanted.insert(item.toString());
      }
    } else {
      if (!UIElements::validAttributeValue(UIElements::AttributeKind::Scalar,
                                           value))
        throw std::runtime_error(
            "UIAttributeError: select exige texto ou numero finito.");
      wanted.insert(value.toString());
    }
    const auto values = options(select);
    auto missing = wanted;
    for (const auto &option : values)
      missing.erase(optionValue(*option));
    if (!missing.empty())
      throw std::runtime_error(
          "UIAttributeError: valor nao pertence as opcoes do select.");
    bool chosen = false;
    for (const auto &option : values) {
      const bool match =
          wanted.count(optionValue(*option)) && (multiple || !chosen);
      option->attributes["selected"] = Value::fromBoolean(match);
      if (match) {
        chosen = true;
      }
    }
  }
  const UIElement *formOwner(const UIElement &element) const {
    const UIElement *result = nullptr;
    const auto visit = [&](const auto &self, const UIElement &node,
                           const UIElement *form) -> bool {
      if (node.elementType == "form")
        form = &node;
      if (&node == &element) {
        result = form;
        return true;
      }
      for (const auto &child : node.children)
        if (self(self, *child, form))
          return true;
      return false;
    };
    visit(visit, *spec.root, nullptr);
    return result;
  }
  void synchronizeRadio(UIElement &element) {
    const auto group = element.attributes.find("name");
    if (!radio(element) || !flag(element, "checked") ||
        group == element.attributes.end() || group->second.texto.empty())
      return;
    const auto owner = formOwner(element);
    const auto visit = [&](const auto &self, UIElement &node,
                           const UIElement *form) -> void {
      if (node.elementType == "form")
        form = &node;
      const auto name = node.attributes.find("name");
      if (&node != &element && radio(node) && name != node.attributes.end() &&
          name->second.texto == group->second.texto && form == owner)
        node.attributes["checked"] = Value::fromBoolean(false);
      for (const auto &child : node.children)
        self(self, *child, form);
    };
    visit(visit, *spec.root, nullptr);
  }
  void setAttribute(UIElement &element, const std::string &inputName,
                    const Value &input) {
    const auto name = UIElements::attributeName(inputName);
    const auto kind = UIElements::attribute(element.elementType, name);
    if (kind == UIElements::AttributeKind::Event)
      throw std::runtime_error(
          "UIAttributeError: handlers so podem ser definidos na arvore ui().");
    if (!UIElements::validAttributeValue(kind, input))
      throw std::runtime_error("UIAttributeError: tipo invalido para '" + name +
                               "'.");
    auto value = input;
    if (name == "id") {
      if (value.texto.empty())
        throw std::runtime_error("UIIdError: id nao pode ser vazio.");
      const auto existing =
          [&](const auto &self,
              const std::shared_ptr<UIElement> &node) -> bool {
        const auto attr = node->attributes.find("id");
        if (node.get() != &element && attr != node->attributes.end() &&
            attr->second.texto == value.texto)
          return true;
        for (const auto &child : node->children)
          if (self(self, child))
            return true;
        return false;
      };
      if (existing(existing, spec.root))
        throw std::runtime_error("UIIdError: id duplicado: " + value.texto);
    }
    if (name == "type" && element.elementType == "input")
      value = Value::fromString(UIElements::inputType(value.texto));
    if (name == "src" && element.elementType == "img" &&
        !spec.root->sourceDirectory.empty()) {
      const auto path = std::filesystem::u8path(value.texto);
      if (path.is_relative())
        value = Value::fromString(
            (std::filesystem::u8path(spec.root->sourceDirectory) / path)
                .lexically_normal()
                .u8string());
    }
    element.attributes[name] = std::move(value);
    if (name == "checked" || name == "name" || name == "type")
      synchronizeRadio(element);
    if (element.elementType == "option" &&
        (name == "selected" || name == "value")) {
      const auto invalidate = [&](const auto &self, UIElement &node,
                                  UIElement *select) -> bool {
        if (node.elementType == "select")
          select = &node;
        if (&node == &element) {
          if (select) {
            select->attributes.erase("value");
            if (name == "selected" && flag(element, "selected") &&
                !flag(*select, "multiple"))
              for (const auto &option : options(*select))
                if (option.get() != &element)
                  option->attributes["selected"] = Value::fromBoolean(false);
          }
          return true;
        }
        for (const auto &child : node.children)
          if (self(self, *child, select))
            return true;
        return false;
      };
      invalidate(invalidate, *spec.root, nullptr);
    }
  }
};
} // namespace

Module *UIModule::criar() {
  auto *module = new Module("ui");
  module->definirNativo("janela", [](const std::vector<Value> &args) {
    if (!args.empty())
      throw std::runtime_error(
          "UIWindowError: ui.janela() não recebe argumentos.");
    return Value::fromNative(std::make_shared<UIWindow>());
  });
  module->definirNativo("window", [](const std::vector<Value> &args) {
    if (!args.empty())
      throw std::runtime_error(
          "UIWindowError: ui.window() não recebe argumentos.");
    return Value::fromNative(std::make_shared<UIWindow>());
  });
  return module;
}

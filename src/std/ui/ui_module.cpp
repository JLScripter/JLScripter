#include "std/ui/ui_module.hpp"
#include "std/ui/ui_renderer.hpp"
#include "std/style/style_module.hpp"
#include "std/style/style_object.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/object.hpp"
#include "runtime/core/call_arguments.hpp"
#include <stdexcept>

namespace
{
    class UIWindow final : public NativeObject
    {
    public:
        UIWindow() : NativeObject("ui-window") { spec.title = "JLScript"; }
        bool possuiMetodo(const std::string &name) const override
        {
            return name == "titulo" || name == "title" || name == "nome" || name == "name" ||
                   name == "dispositivo" || name == "device" || name == "orientacao" || name == "orientation" ||
                   name == "icone" || name == "icon" || name == "informacoes" || name == "info" ||
                   name == "ui" || name == "style" || name == "abrir" || name == "open";
        }
        Value executarMetodo(const std::string &name, const std::vector<Value> &args) override
        {
            if (name == "titulo" || name == "title")
            {
                if (args.size() != 1 || args[0].tipo != ValueType::STRING || args[0].texto.empty())
                    throw std::runtime_error("UIWindowError: titulo() exige um texto não vazio.");
                spec.title = args[0].texto;
                return Value::null();
            }
            if (name == "nome" || name == "name")
            {
                if (args.size() != 1 || args[0].tipo != ValueType::STRING || args[0].texto.empty())
                    throw std::runtime_error("UIWindowError: nome()/name() exige um texto não vazio.");
                spec.applicationName = args[0].texto;
                return Value::null();
            }
            if (name == "dispositivo" || name == "device")
            {
                if (args.size() != 1 || args[0].tipo != ValueType::STRING)
                    throw std::runtime_error("UIWindowError: dispositivo()/device() exige texto.");
                spec.device = UIDevices::parseDevice(args[0].texto);
                if (args[0].texto == "iphone")
                    spec.platform = UIPlatform::Ios;
                return Value::null();
            }
            if (name == "orientacao" || name == "orientation")
            {
                if (args.size() != 1 || args[0].tipo != ValueType::STRING)
                    throw std::runtime_error("UIWindowError: orientacao()/orientation() exige texto.");
                spec.orientation = UIDevices::parseOrientation(args[0].texto);
                return Value::null();
            }
            if (name == "icone" || name == "icon")
            {
                if (args.size() != 1 || args[0].tipo != ValueType::STRING || args[0].texto.empty())
                    throw std::runtime_error("UIWindowError: icone()/icon() exige um caminho não vazio.");
                spec.iconPath = args[0].texto;
                return Value::null();
            }
            if (name == "informacoes" || name == "info")
            {
                if (!args.empty())
                    throw std::runtime_error("UIWindowError: informacoes()/info() não recebe argumentos.");
                const DevicePreset selected = UIDevices::preset(spec.device);
                auto *result = new Object();
                const bool english = name == "info";
                result->definir(english ? "name" : "nome", Value::fromString(spec.applicationName));
                result->definir(english ? "device" : "dispositivo", Value::fromString(UIDevices::name(spec.device)));
                result->definir(english ? "platform" : "plataforma", Value::fromString(UIDevices::platformName(spec.platform)));
                result->definir(english ? "orientation" : "orientacao", Value::fromString(UIDevices::orientationName(spec.orientation)));
                result->definir(english ? "width" : "largura", Value::fromNumber(spec.viewportWidth.value_or(selected.width)));
                result->definir(english ? "height" : "altura", Value::fromNumber(spec.viewportHeight.value_or(selected.height)));
                return Value::fromObject(result);
            }
            if (name == "ui")
            {
                if (args.size() != 1 || args[0].tipo != ValueType::NATIVE_OBJECT)
                    throw std::runtime_error("UIElementError: ui() exige uma árvore div { ... }.");
                auto root = std::dynamic_pointer_cast<UIElement>(args[0].nativo);
                if (!root || root->elementType != "root")
                    throw std::runtime_error("UIElementError: ui() exige uma árvore div { ... }.");
                spec.root = std::move(root);
                return Value::null();
            }
            if (name == "style")
            {
                if (args.size() != 1)
                    throw std::runtime_error("UIStyleError: style() exige um objeto de estilo.");
                std::shared_ptr<StyleObject> normalized;
                if (args[0].tipo == ValueType::OBJECT && args[0].objeto)
                    normalized = StyleModule::criarEstilo(args[0].objeto);
                else if (args[0].tipo == ValueType::NATIVE_OBJECT)
                    normalized = std::dynamic_pointer_cast<StyleObject>(args[0].nativo);
                if (!normalized || normalized->kind() != StyleObject::Kind::Style)
                    throw std::runtime_error("UIStyleError: style() exige um objeto de estilo, não um tema.");
                spec.style = std::move(normalized);
                return Value::null();
            }
            if (name == "abrir" || name == "open")
            {
                if (!args.empty())
                    throw std::runtime_error("UIWindowError: abrir() não recebe argumentos.");
                if (!spec.root)
                    throw std::runtime_error("UIWindowError: defina a interface com ui() antes de abrir().");
                if (opened)
                    throw std::runtime_error("UIWindowError: esta janela já está aberta.");
                const UIPreviewOverride override = UIDevices::previewOverride();
                if (override.enabled)
                {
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
                opened = true;
                try
                {
                    UIRenderer::create()->open(spec);
                }
                catch (...)
                {
                    opened = false;
                    throw;
                }
                opened = false;
                return Value::null();
            }
            return NativeObject::executarMetodo(name, args);
        }
        Value executarMetodoNomeado(const std::string &name, const CallArguments &arguments) override
        {
            if (name != "dispositivo" && name != "device")
                return NativeObject::executarMetodoNomeado(name, arguments);
            if (arguments.positional.size() != 1 || arguments.positional[0].tipo != ValueType::STRING)
                throw std::runtime_error("UIWindowError: dispositivo()/device() exige o tipo do dispositivo.");
            for (const auto &item : arguments.named)
                if (item.first != "sistema" && item.first != "system" && item.first != "largura" &&
                    item.first != "width" && item.first != "altura" && item.first != "height")
                    throw std::runtime_error("ArgumentError: argumento nomeado desconhecido '" + item.first + "'.");
            executarMetodo(name, arguments.positional);
            const auto named = [&](const std::string &pt, const std::string &en) -> const Value *
            {
                const auto first = arguments.named.find(pt);
                if (first != arguments.named.end())
                    return &first->second;
                const auto second = arguments.named.find(en);
                return second == arguments.named.end() ? nullptr : &second->second;
            };
            if (const Value *system = named("sistema", "system"))
            {
                if (system->tipo != ValueType::STRING)
                    throw std::runtime_error("UIWindowError: sistema/system exige texto.");
                spec.platform = UIDevices::parsePlatform(system->texto);
            }
            if (const Value *width = named("largura", "width"))
                spec.viewportWidth = UIDevices::lengthPixels(*width, "largura/width");
            if (const Value *height = named("altura", "height"))
                spec.viewportHeight = UIDevices::lengthPixels(*height, "altura/height");
            return Value::null();
        }
        std::string representar() const override { return "[UI Window: " + spec.title + "]"; }

    private:
        UIWindowSpec spec;
        bool opened = false;
    };
}

Module *UIModule::criar()
{
    auto *module = new Module("ui");
    module->definirNativo("janela", [](const std::vector<Value> &args)
                          {
        if (!args.empty()) throw std::runtime_error("UIWindowError: ui.janela() não recebe argumentos.");
        return Value::fromNative(std::make_shared<UIWindow>()); });
    module->definirNativo("window", [](const std::vector<Value> &args)
                          {
        if (!args.empty()) throw std::runtime_error("UIWindowError: ui.window() não recebe argumentos.");
        return Value::fromNative(std::make_shared<UIWindow>()); });
    return module;
}

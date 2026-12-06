#include "std/ui/ui_document.hpp"
#include "std/ui/ui_defaults.hpp"
#include "std/ui/ui_layout.hpp"
#include "std/ui/ui_viewport.hpp"
#include "std/ui/ui_preview_layout.hpp"
#include "std/ui/ui_preview_motion.hpp"
#include "runtime/execution/preview_session.hpp"
#include "std/style/style_module.hpp"
#include "std/style/style_registry.hpp"
#include "std/style/style_sheet.hpp"
#include "runtime/core/object.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
    void check(bool value, const char *description)
    {
        if (!value)
            throw std::runtime_error(description);
    }
    std::shared_ptr<UIElement> element(const std::string &name, std::vector<std::shared_ptr<UIElement>> children = {})
    {
        return std::make_shared<UIElement>(name, "", std::unordered_map<std::string, Value>{}, std::move(children));
    }
    std::shared_ptr<StyleObject> style(std::initializer_list<std::pair<std::string, Value>> properties)
    {
        Object source;
        for (const auto &property : properties)
            source.definir(property.first, property.second);
        return StyleModule::criarEstilo(&source);
    }
    UILayout::Node layout(UIDocument &document, int width, int height, const UIPreviewSettings &settings,
                          const std::shared_ptr<StyleObject> &author = nullptr, const std::shared_ptr<StyleObject> &legacy = nullptr)
    {
        return UILayout::measure(document.root, {width, height}, [&](const UIElement &node)
                                 {
        auto result=UIDefaultStyles::element(node.elementType,settings,legacy);
        if(node.elementType=="body") result=StyleRegistry::compose(result,author);
        return result; }, [](const UIElement &node, const std::shared_ptr<StyleObject> &, int font)
                                 { return std::make_pair(80, UIDefaultStyles::contentHeight(node.elementType, font)); });
    }
}
int main()
{
    try
    {
        const auto source = element("root", {element("h1"), element("text"), element("button")});
        auto document = UIDocument::create(source);
        check(document.generatedBody && document.root->children.size() == 1, "automatic body missing");
        check(document.root->children[0]->elementType == "body" && document.body->children.size() == 3, "body is not a real node");
        check(source->children.size() == 3 && source->children[0]->elementType == "h1", "source tree mutated");
        for (int i = 0; i < 10; ++i)
        {
            document.setAutomaticBody(false);
            check(document.root->children.size() == 3, "body off");
            document.setAutomaticBody(true);
        }
        check(document.root->children.size() == 1 && document.body->children.size() == 3, "body duplicated after toggles");
        auto explicitSource = element("root", {element("body", {element("h1")})});
        explicitSource->children[0]->attributes["id"] = Value::fromString("app");
        auto explicitDoc = UIDocument::create(explicitSource);
        check(!explicitDoc.generatedBody && explicitDoc.body->attributes.at("id").texto == "app", "explicit body/id lost");
        explicitDoc.setAutomaticBody(false);
        check(explicitDoc.root->children[0] == explicitDoc.body, "explicit body removed by preview");
        bool invalid = false;
        try
        {
            UIDocument::create(element("root", {element("body", {element("body")})}));
        }
        catch (const std::exception &)
        {
            invalid = true;
        }
        check(invalid, "nested body accepted");
        auto html = UIDocument::create(element("root", {element("html", {element("h1")})}));
        check(html.root->elementType == "root" && html.root->children[0]->children[0]->elementType == "body", "html wrapping invalid");
        UIPreviewSettings settings;
        const auto defaults = UIDefaultStyles::element("body", settings);
        check(defaults->properties().at("fundo").texto == "white", "body default background");
        check(defaults->properties().at("cor").texto == "black", "body default color");
        check(defaults->properties().at("margemTopo").numero == 8 && defaults->properties().at("paddingTopo").numero == 0, "body margin/padding defaults");
        auto boxes = layout(document, 390, 844, settings);
        const auto &body = boxes.children.at(0).box;
        check(body.border.x == 8 && body.border.y == 8 && body.border.width == 374 && body.border.height == 828, "body available area");
        check(boxes.children[0].children[2].box.border.width < 200, "button should use intrinsic width");
        auto unwrapped = UIDocument::create(source);
        unwrapped.setAutomaticBody(false);
        const auto flatBoxes = layout(unwrapped, 390, 844, settings);
        check(flatBoxes.children[1].box.border.y == flatBoxes.children[0].advance + 10, "body toggle removed legacy root gap");
        const auto full = style({{"width", Value::fromStyleLength(100, StyleUnit::PERCENT)},
                                 {"height", Value::fromStyleLength(100, StyleUnit::PERCENT)},
                                 {"padding", Value::fromNumber(24)}});
        boxes = layout(document, 390, 844, settings, full);
        check(boxes.children[0].box.border.width == 374 && boxes.children[0].box.border.height == 828, "100% body overflow");
        check(boxes.children[0].box.content.x == 32 && boxes.children[0].box.content.width == 326, "body padding mixed with margin");
        settings.defaultMargin = false;
        settings.bodyPadding = 16;
        boxes = layout(document, 390, 844, settings);
        check(boxes.children[0].box.border.x == 0 && boxes.children[0].box.content.x == 16, "preview margin/padding independent");
        settings.resetDefaults = true;
        boxes = layout(document, 390, 844, settings);
        check(boxes.children[0].box.content.x == 0, "reset defaults");
        const auto explicitStyle = style({{"margin", Value::fromNumber(20)}, {"padding", Value::fromNumber(12)}, {"background", Value::fromString("red")}});
        boxes = layout(document, 390, 844, settings, explicitStyle);
        check(boxes.children[0].box.border.x == 20 && boxes.children[0].box.content.x == 32, "author did not override reset/default");
        settings = {};
        boxes = layout(document, 800, 600, settings, nullptr, style({{"padding", Value::fromNumber(20)}}));
        check(boxes.children[0].box.border.x == 0 && boxes.children[0].box.content.x == 20, "legacy double inset");
        auto second = UIDocument::create(source);
        document.body->children[0]->attributes["id"] = Value::fromString("changed");
        check(second.body->children[0]->attributes.empty() && source->children[0]->attributes.empty(), "window/source state leak");
        UIViewport view;
        view.resizeHost(1000, 700);
        check(view.width == 1000 && view.height == 700 && view.scale == 1, "desktop auto");
        view.zoom = .75;
        view.resizeHost(1000, 700);
        check(view.width == 1000 && view.height == 700 && view.physicalWidth == 750 && view.x == 125, "zoom changed logical viewport");
        view.select(UIDevice::Mobile, 390, 844);
        view.fit = true;
        view.resizeHost(1000, 760);
        check(view.width == 390 && view.height == 844 && view.physicalHeight <= 760 && view.x > 0, "mobile fit");
        const auto logicalWidth = view.width;
        view.resizeHost(600, 500);
        check(view.width == logicalWidth && view.height == 844, "fixed viewport changed on resize");
        check(std::abs(static_cast<double>(view.physicalWidth) / view.physicalHeight - 390.0 / 844) < .004, "fit aspect ratio");
        view.orient(UIOrientation::Landscape);
        check(view.width == 844 && view.height == 390, "orientation");
        view.fit = false;
        view.zoom = 1.5;
        view.resizeHost(600, 300);
        check(std::abs((view.x + view.physicalWidth / 2.0) - 300) <= .5 && std::abs((view.y + view.physicalHeight / 2.0) - 150) <= .5, "oversized viewport not centered");
        view.select(UIDevice::Mobile, 390, 844);
        view.fit = true;
        for (const auto size : {std::pair<int, int>{1000, 760}, {801, 601}, {600, 400}, {1920, 1080}})
        {
            view.resizeHost(size.first, size.second);
            check(std::abs(view.x + view.physicalWidth / 2.0 - size.first / 2.0) <= .5, "mobile not horizontally centered");
            check(std::abs(view.y + view.physicalHeight / 2.0 - size.second / 2.0) <= .5, "mobile not vertically centered");
        }
        const UILayout::Viewport mobile{390, 844};
        check(UILayout::pixels(Value::fromStyleLength(100, StyleUnit::VW), 0, mobile, 16, "vw") == 390, "vw uses host width");
        check(UILayout::pixels(Value::fromStyleLength(100, StyleUnit::VH), 0, mobile, 16, "vh") == 844, "vh uses host height");
        check(UILayout::pixels(Value::fromStyleLength(100, StyleUnit::VMIN), 0, mobile, 16, "vmin") == 390, "vmin");
        check(UILayout::pixels(Value::fromStyleLength(100, StyleUnit::VMAX), 0, mobile, 16, "vmax") == 844, "vmax");
        check(UIViewport::presets().size() == 10, "missing viewport presets");
        UIPreviewTransition motion;
        motion.target(1, 100, 160);
        check(motion.sample(100) == 0 && motion.active(), "motion starts without blocking");
        const double mid = motion.sample(180);
        check(mid > 0 && mid < 1, "motion has no intermediate frames");
        motion.target(0, 180, 120);
        check(std::abs(motion.sample(180) - mid) < .0001, "hover reversal jumped");
        check(motion.sample(300) == 0 && !motion.active(), "motion timer never finishes");
        motion.target(1, 400, 0);
        check(motion.sample(400) == 1 && !motion.active(), "reduced motion ignored");
        check(RuntimePreview::current() == nullptr, "preview session leaked");
        {
            RuntimePreview::FileSession session;
            auto *first = RuntimePreview::current();
            first->presentation = 42;
            try
            {
                throw RuntimePreview::ReloadRequested{};
            }
            catch (const RuntimePreview::ReloadRequested &)
            {
            }
            check(std::any_cast<int>(first->presentation) == 42, "presentation lost across restart");
            {
                RuntimePreview::FileSession nested;
                check(RuntimePreview::current() != first, "nested session shared state");
            }
            check(RuntimePreview::current() == first, "nested session not restored");
        }
        check(RuntimePreview::current() == nullptr, "file session survived execution");
        check(!RuntimePreview::isOpen(), "preview controller leaked");
        int actions=0;
        {
            RuntimePreview::Attachment attached([&](RuntimePreview::Action action){actions+=action==RuntimePreview::Action::Reload?10:1;});
            check(RuntimePreview::isOpen(), "preview controller did not attach");
            check(RuntimePreview::send(RuntimePreview::Action::Reload) && actions==10, "reload not dispatched to live preview");
            RuntimePreview::reset();
            check(actions==11, "reset not dispatched");
        }
        check(!RuntimePreview::isOpen() && !RuntimePreview::send(RuntimePreview::Action::Close), "closed preview accepts requests");
        {
            RuntimePreview::FileSession session("same-file.jls");RuntimePreview::current()->presentation=42;
        }
        {
            RuntimePreview::FileSession session("same-file.jls");
            check(std::any_cast<int>(RuntimePreview::current()->presentation)==42,"same-file preview presentation not reused");
        }
        {
            RuntimePreview::FileSession session("other-file.jls");
            check(!RuntimePreview::current()->presentation.has_value(),"preview settings leaked to another file");
        }
        for (const double dpi : {1.0, 1.25, 1.5, 2.0})
            for (const auto size : {std::pair<int, int>{1448, 976}, {1000, 760}, {320, 400}, {200, 150}, {1, 1}})
                for (const bool advanced : {false, true})
                {
                    const auto panel = UIPreviewPanelLayout::fit(size.first, size.second, dpi, advanced);
                    check(panel.width > 0 && panel.height > 0 && panel.x >= 0 && panel.y >= 0, "panel has invalid bounds");
                    check(panel.x + panel.width <= size.first && panel.y + panel.height <= size.second, "panel exceeds host");
                    check(panel.bodyHeight > 0 && panel.header + panel.bodyHeight + panel.footer <= panel.height, "panel clips fixed controls");
                    check(panel.clampScroll(-10) == 0 && panel.clampScroll(100000) == panel.scrollLimit(), "panel scroll clamp");
                }
        for (const auto &preset : UIViewport::presets())
            UIViewport::validate(preset.width, preset.height);
        for (const int dimension : {0, -1, 10001})
        {
            invalid = false;
            try
            {
                UIViewport::validate(dimension, 600);
            }
            catch (const std::exception &)
            {
                invalid = true;
            }
            check(invalid, "invalid custom viewport accepted");
        }
        UIViewport other;
        view.reset();
        view.resizeHost(900, 650);
        check(other.width == 800 && view.width == 900, "viewport isolation/reset");
        UIDevices::setDevelopmentMode(false);
        check(!UIDevices::developmentMode(), "release dev mode");
        UIDevices::setDevelopmentMode(true);
        const auto border = style({{"width", Value::fromNumber(100)}, {"padding", Value::fromNumber(10)}, {"borderWidth", Value::fromNumber(2)}});
        auto tree = UILayout::measure(explicitDoc.root, {800, 600}, [&](const UIElement &)
                                      { return border; }, [](const UIElement &, const std::shared_ptr<StyleObject> &, int)
                                      { return std::make_pair(50, 24); });
        check(tree.children[0].box.border.width == 100 && tree.children[0].box.content.width == 76, "border-box");
        const auto content = style({{"width", Value::fromNumber(100)}, {"padding", Value::fromNumber(10)}, {"borderWidth", Value::fromNumber(2)}, {"modeloCaixa", Value::fromString("caixa-conteudo")}});
        tree = UILayout::measure(explicitDoc.root, {800, 600}, [&](const UIElement &)
                                 { return content; }, [](const UIElement &, const std::shared_ptr<StyleObject> &, int)
                                 { return std::make_pair(50, 24); });
        check(tree.children[0].box.border.width == 124 && tree.children[0].box.content.width == 100, "content-box/PT alias");
        std::cout << "UI_VIEWPORT_OK: body, defaults, box model, presets, resize, units, zoom, fit, isolation, release mode\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

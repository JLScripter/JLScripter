#pragma once

#include "std/ui/ui_element.hpp"
#include "std/ui/ui_device.hpp"
#include <memory>
#include <string>

class StyleObject;

struct UIWindowSpec
{
    std::string applicationName;
    std::string title;
    std::shared_ptr<UIElement> root;
    std::shared_ptr<StyleObject> style;
    UIDevice device = UIDevice::Unspecified;
    UIPlatform platform = UIPlatform::Native;
    UIOrientation orientation = UIOrientation::Auto;
    std::optional<int> viewportWidth;
    std::optional<int> viewportHeight;
    std::string iconPath;
    bool preview = false;
};

class UIRenderer
{
public:
    virtual ~UIRenderer() = default;
    virtual void open(const UIWindowSpec &window) = 0; // blocks until close
    static std::unique_ptr<UIRenderer> create();
};

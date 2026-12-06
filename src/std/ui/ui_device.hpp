#pragma once

#include "runtime/core/value.hpp"

#include <optional>
#include <string>

enum class UIDevice
{
    Unspecified,
    Mobile,
    Tablet,
    Desktop,
    Tv,
    Car,
    Web
};
enum class UIPlatform
{
    Native,
    Windows,
    Android,
    Ios,
    Web,
    AndroidTv
};
enum class UIOrientation
{
    Auto,
    Portrait,
    Landscape
};

struct DevicePreset
{
    UIDevice device = UIDevice::Desktop;
    int width = 1280;
    int height = 720;
    UIOrientation orientation = UIOrientation::Landscape;
    double pixelRatio = 1.0;
    bool touch = false;
    bool mouse = true;
    bool keyboard = true;
};

struct UIPreviewOverride
{
    bool enabled = false;
    std::optional<UIDevice> device;
    std::optional<UIPlatform> platform;
    std::optional<UIOrientation> orientation;
    std::optional<int> width;
    std::optional<int> height;
};

namespace UIDevices
{
    UIDevice parseDevice(const std::string &value);
    UIPlatform parsePlatform(const std::string &value);
    UIOrientation parseOrientation(const std::string &value);
    DevicePreset preset(UIDevice device);
    std::string name(UIDevice device);
    std::string platformName(UIPlatform platform);
    std::string orientationName(UIOrientation orientation);
    int lengthPixels(const Value &value, const std::string &argument);
    void setPreviewOverride(UIPreviewOverride value);
    UIPreviewOverride previewOverride();
    void clearPreviewOverride();
    bool developmentMode();
    void setDevelopmentMode(bool enabled);
}

#include "std/ui/ui_device.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <stdexcept>

namespace
{
    thread_local UIPreviewOverride currentOverride;
    thread_local bool development = true;

    std::string lower(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch)
                       { return static_cast<char>(std::tolower(ch)); });
        return value;
    }
}

UIDevice UIDevices::parseDevice(const std::string &raw)
{
    const std::string value = lower(raw);
    if (value == "mobile" || value == "celular" || value == "iphone")
        return UIDevice::Mobile;
    if (value == "tablet")
        return UIDevice::Tablet;
    if (value == "desktop")
        return UIDevice::Desktop;
    if (value == "tv")
        return UIDevice::Tv;
    if (value == "car" || value == "carro")
        return UIDevice::Car;
    if (value == "web")
        return UIDevice::Web;
    throw std::runtime_error("UIDeviceError: dispositivo desconhecido '" + raw + "'. Use mobile/celular, tablet, desktop, tv, car/carro ou web.");
}

UIPlatform UIDevices::parsePlatform(const std::string &raw)
{
    const std::string value = lower(raw);
    if (value.empty() || value == "native" || value == "nativo")
        return UIPlatform::Native;
    if (value == "windows")
        return UIPlatform::Windows;
    if (value == "android")
        return UIPlatform::Android;
    if (value == "ios" || value == "iphone")
        return UIPlatform::Ios;
    if (value == "web")
        return UIPlatform::Web;
    if (value == "android-tv" || value == "androidtv")
        return UIPlatform::AndroidTv;
    throw std::runtime_error("UIPlatformError: plataforma desconhecida '" + raw + "'.");
}

UIOrientation UIDevices::parseOrientation(const std::string &raw)
{
    const std::string value = lower(raw);
    if (value == "portrait" || value == "retrato")
        return UIOrientation::Portrait;
    if (value == "landscape" || value == "paisagem")
        return UIOrientation::Landscape;
    if (value == "auto" || value == "automatica")
        return UIOrientation::Auto;
    throw std::runtime_error("UIOrientationError: orientação desconhecida '" + raw + "'. Use portrait/retrato ou landscape/paisagem.");
}

DevicePreset UIDevices::preset(UIDevice device)
{
    switch (device)
    {
    case UIDevice::Mobile:
        return {device, 390, 844, UIOrientation::Portrait, 3.0, true, false, true};
    case UIDevice::Tablet:
        return {device, 768, 1024, UIOrientation::Portrait, 2.0, true, false, true};
    case UIDevice::Tv:
        return {device, 1920, 1080, UIOrientation::Landscape, 1.0, false, false, false};
    case UIDevice::Car:
        return {device, 1280, 480, UIOrientation::Landscape, 1.0, true, false, false};
    case UIDevice::Web:
        return {device, 1280, 720, UIOrientation::Landscape, 1.0, false, true, true};
    case UIDevice::Unspecified:
    case UIDevice::Desktop:
        return {UIDevice::Desktop, 1280, 720, UIOrientation::Landscape, 1.0, false, true, true};
    }
    return {};
}

std::string UIDevices::name(UIDevice value)
{
    switch (value)
    {
    case UIDevice::Mobile:
        return "Mobile";
    case UIDevice::Tablet:
        return "Tablet";
    case UIDevice::Desktop:
        return "Desktop";
    case UIDevice::Tv:
        return "TV";
    case UIDevice::Car:
        return "Car";
    case UIDevice::Web:
        return "Web";
    default:
        return "Desktop";
    }
}

std::string UIDevices::platformName(UIPlatform value)
{
    switch (value)
    {
    case UIPlatform::Windows:
        return "Windows";
    case UIPlatform::Android:
        return "Android";
    case UIPlatform::Ios:
        return "iOS";
    case UIPlatform::Web:
        return "Web";
    case UIPlatform::AndroidTv:
        return "Android TV";
    default:
        return "Native";
    }
}

std::string UIDevices::orientationName(UIOrientation value)
{
    return value == UIOrientation::Portrait ? "Portrait" : value == UIOrientation::Landscape ? "Landscape"
                                                                                             : "Auto";
}

int UIDevices::lengthPixels(const Value &value, const std::string &argument)
{
    double amount = 0;
    if (value.tipo == ValueType::NUMBER)
        amount = value.numero;
    else if (value.tipo == ValueType::STYLE_LENGTH && value.comprimento.unit == StyleUnit::PX)
        amount = value.comprimento.value;
    else
        throw std::runtime_error("UIWindowError: '" + argument + "' exige número ou medida em px.");
    if (!std::isfinite(amount) || amount < 100 || amount > 10000)
        throw std::runtime_error("UIWindowError: '" + argument + "' deve ficar entre 100 e 10000 px.");
    return static_cast<int>(std::lround(amount));
}

void UIDevices::setPreviewOverride(UIPreviewOverride value) { currentOverride = std::move(value); }
UIPreviewOverride UIDevices::previewOverride() { return currentOverride; }
void UIDevices::clearPreviewOverride() { currentOverride = {}; }
bool UIDevices::developmentMode() { return development; }
void UIDevices::setDevelopmentMode(bool enabled) { development = enabled; }

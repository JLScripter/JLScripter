#include "std/ui/ui_viewport.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

const std::vector < UIViewportPreset > & UIViewport::presets() {
    static const std::vector < UIViewportPreset > values = {
        {
            UIDevice::Desktop,
            1920,
            1080
        },
        {
            UIDevice::Desktop,
            1440,
            900
        },
        {
            UIDevice::Desktop,
            1366,
            768
        },
        {
            UIDevice::Desktop,
            1280,
            720
        },
        {
            UIDevice::Tablet,
            1024,
            768
        },
        {
            UIDevice::Tablet,
            768,
            1024
        },
        {
            UIDevice::Mobile,
            430,
            932
        },
        {
            UIDevice::Mobile,
            412,
            915
        },
        {
            UIDevice::Mobile,
            390,
            844
        },
        {
            UIDevice::Mobile,
            375,
            667
        }
    };
    return values;
}
void UIViewport::validate(int w, int h) {
    if (w < 100 || h < 100 || w > 10000 || h > 10000)
    throw std::runtime_error("UIViewportError: largura e altura devem ficar entre 100 e 10000 px.");
}
void UIViewport::select(UIDevice selected, int w, int h) {
    validate(w, h);
    device = selected;
    width = w;
    height = h;
    automatic = false;
    orientation = w <= h?UIOrientation::Portrait: UIOrientation::Landscape;
}
void UIViewport::orient(UIOrientation selected) {
    orientation = selected;
    if ((selected == UIOrientation::Portrait && width > height) ||
        (selected == UIOrientation::Landscape && height > width))
    std::swap(width, height);
    automatic = false;
}
void UIViewport::resizeHost(int w, int h) {
    w = std::max(1, w);
    h = std::max(1, h);
    if (automatic) {
        width = w;
        height = h;
    }
    if (!std::isfinite(zoom) || zoom < 0.25 || zoom > 3)
    throw std::runtime_error("UIViewportError: zoom deve ficar entre 25% e 300%.");
    // The workspace inset belongs to preview presentation, never to body layout.
    const int inset = automatic?0: 24;
    scale = fit?std::min({
        1.0,
        static_cast < double >(std::max(1, w - inset * 2)) / width,
        static_cast < double >(std::max(1, h - inset * 2)) / height
        })
    : zoom;
    physicalWidth = std::max(1, static_cast < int >(std::lround(width * scale)));
    physicalHeight = std::max(1, static_cast < int >(std::lround(height * scale)));
    // Keep the viewport center aligned with the host center at every zoom.
    // Oversized previews are clipped symmetrically, not pinned to the top-left.
    x = static_cast < int >(std::lround((w - physicalWidth) / 2.0));
    y = static_cast < int >(std::lround((h - physicalHeight) / 2.0));
}
void UIViewport::reset() {
    * this = UIViewport {
};
}

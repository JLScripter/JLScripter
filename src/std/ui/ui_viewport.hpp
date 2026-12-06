#pragma once
#include "std/ui/ui_device.hpp"
#include <vector>

struct UIViewportPreset
{
    UIDevice device;
    int width;
    int height;
};
struct UIPreviewSettings
{
    bool automaticBody = true, defaultBackground = true, defaultMargin = true;
    bool resetDefaults = false, showFrame = true, showSize = false, showSafeArea = false, showGrid = false;
    int bodyPadding = 0;
    int safeAreaTop = 24, safeAreaRight = 0, safeAreaBottom = 24, safeAreaLeft = 0;
};

// Logical document metrics are independent of host pixels and presentation zoom.
class UIViewport
{
public:
    int width = 800, height = 600;
    UIDevice device = UIDevice::Desktop;
    UIOrientation orientation = UIOrientation::Auto;
    bool automatic = true, fit = false;
    double zoom = 1.0, scale = 1.0;
    int x = 0, y = 0, physicalWidth = 800, physicalHeight = 600;
    static const std::vector<UIViewportPreset> &presets();
    static void validate(int width, int height);
    void select(UIDevice device, int width, int height);
    void orient(UIOrientation orientation);
    void resizeHost(int width, int height);
    void reset();
};

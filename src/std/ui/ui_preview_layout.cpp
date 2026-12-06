#include "std/ui/ui_preview_layout.hpp"
#include <algorithm>
#include <cmath>

int UIPreviewPanelLayout::scrollLimit() const
{
    return std::max(0, contentHeight - bodyHeight);
}

int UIPreviewPanelLayout::clampScroll(int offset) const
{
    return std::clamp(offset, 0, scrollLimit());
}

UIPreviewPanelLayout UIPreviewPanelLayout::fit(int hostWidth, int hostHeight, double scale, bool expanded)
{
    if (!std::isfinite(scale) || scale <= 0)
        scale = 1;
    const auto px = [scale](int value)
    { return static_cast<int>(std::lround(value * scale)); };
    hostWidth = std::max(1, hostWidth);
    hostHeight = std::max(1, hostHeight);
    const int inset = std::min(px(16), std::max(0, (hostWidth - 1) / 2));
    UIPreviewPanelLayout result;
    result.width = std::min(px(360), hostWidth - inset * 2);
    result.compact = result.width < px(350);
    result.header = std::min(px(52), std::max(1, hostHeight / 3));
    result.footer = std::min(px(52), std::max(1, hostHeight / 3));
    result.contentHeight = px(expanded ? 730 : 634);
    result.y = std::min(px(58), std::max(0, hostHeight / 6));
    result.height = std::max(1, std::min(result.contentHeight + result.header + result.footer, hostHeight - result.y - px(16)));
    result.header = std::min(result.header, result.height / 3);
    result.footer = std::min(result.footer, result.height / 3);
    result.bodyHeight = std::max(1, result.height - result.header - result.footer);
    result.x = hostWidth - inset - result.width;
    return result;
}

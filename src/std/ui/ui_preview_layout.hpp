#pragma once

// Presentation-only geometry. The application viewport never depends on this.
struct UIPreviewPanelLayout
{
    int x = 0, y = 0, width = 0, height = 0;
    int header = 64, footer = 72, bodyHeight = 0, contentHeight = 710;
    bool compact = false;
    int scrollLimit() const;
    int clampScroll(int offset) const;
    static UIPreviewPanelLayout fit(int hostWidth, int hostHeight, double scale, bool expanded);
};

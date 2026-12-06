#pragma once
#include "std/ui/ui_element.hpp"
#include "std/style/style_object.hpp"
#include <functional>
#include <utility>

namespace UILayout
{
    struct Rect
    {
        int x = 0, y = 0, width = 0, height = 0;
    };
    struct Viewport
    {
        int width = 0, height = 0;
    };
    struct Insets
    {
        int top = 0, right = 0, bottom = 0, left = 0;
    };
    struct BoxModel
    {
        Rect border, content;
        Insets margin, padding;
        int borderWidth = 0;
    };
    struct Node
    {
        std::shared_ptr<UIElement> element;
        BoxModel box;
        int advance = 0;
        bool visible = true;
        std::vector<Node> children;
    };
    using ResolveStyle = std::function<std::shared_ptr<StyleObject>(const UIElement &)>;
    using IntrinsicSize = std::function<std::pair<int, int>(const UIElement &, const std::shared_ptr<StyleObject> &, int)>;
    double length(const Value &value, double basis, const Viewport &viewport, double fontSize, const std::string &name);
    int pixels(const Value &value, double basis, const Viewport &viewport, double fontSize, const std::string &name);
    Node measure(const std::shared_ptr<UIElement> &root, const Viewport &viewport,
                 const ResolveStyle &resolve, const IntrinsicSize &intrinsic, int rootFont = 16, int gap = 10);
}

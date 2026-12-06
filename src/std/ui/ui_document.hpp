#pragma once
#include "std/ui/ui_element.hpp"

// A window owns its document clone; preview operations never change source/AST.
class UIDocument
{
public:
    static UIDocument create(const std::shared_ptr<UIElement> &source);
    std::shared_ptr<UIElement> root, body;
    bool generatedBody = false;
    void setAutomaticBody(bool enabled);

private:
    std::shared_ptr<UIElement> wrapperParent;
    std::vector<std::shared_ptr<UIElement>> unwrapped;
};

#pragma once
#include "std/ui/ui_viewport.hpp"
#include "std/style/style_object.hpp"
#include <string>
#include <memory>
#include <unordered_map>

class UIDefaultStyleRegistry
{
public:
    static std::shared_ptr<StyleObject> get(const std::string &type, bool darkTheme = false);
    static bool has(const std::string &type, bool darkTheme = false);
    static int contentHeight(const std::string &type, int fontSize);
    static bool isInline(const std::string &type);
    static const std::unordered_map<std::string, std::shared_ptr<StyleObject>> &all(bool darkTheme = false);
};

namespace UIDefaultStyles
{
    std::shared_ptr<StyleObject> element(const std::string &type, const UIPreviewSettings &settings,
                                         const std::shared_ptr<StyleObject> &legacyWindow = nullptr);
    int contentHeight(const std::string &type, int fontSize);
    bool isInline(const std::string &type);
}

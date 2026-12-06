#pragma once
#include "std/ui/ui_viewport.hpp"
#include "std/ui/ui_preview_panel_win32.hpp"
#include <functional>
#include <memory>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// Host-owned development chrome. Never creates UIElement/AST nodes.
class UIPreviewPanel;
class UIPreviewChrome
{
public:
    UIPreviewChrome(HWND host, HWND document, UIViewport& viewport, UIPreviewSettings& settings,
                    bool automaticBodyAvailable, std::function<void(bool)> changed,
                    std::function<void()> refresh = {});
    ~UIPreviewChrome();
    bool command(WPARAM wparam, LPARAM lparam);
    bool drawTrigger(const DRAWITEMSTRUCT& draw);
    bool translate(MSG& message);
    void place();
    void toggle();
    void setWebFactory(UIPreviewPanel::WebFactory factory);
    void paintHost(HDC dc);
    void paintDocument(HDC dc);
private:
    HWND host, button=nullptr, sizeLabel=nullptr, overlay=nullptr;
    UIViewport& viewport;
    UIPreviewSettings& settings;
    bool visible=true, automaticBodyAvailable;
    std::function<void(bool)> changed;
    std::function<void()> refresh;
    std::unique_ptr<UIPreviewPanel> panel;
    void apply(UINT command);
    static LRESULT CALLBACK overlayProc(HWND,UINT,WPARAM,LPARAM);
};
#endif

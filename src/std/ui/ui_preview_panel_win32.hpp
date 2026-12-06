#pragma once
#include "std/ui/ui_viewport.hpp"
#include "std/ui/ui_preview_layout.hpp"
#include "std/ui/ui_preview_motion.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace UIPreviewActions
{
enum Command : UINT
{
    Body = 100, Background, Margin, ResetStyles, Frame, Size, Safe, Grid, Auto,
    Portrait, Landscape, Fit, Reset, Custom, PaddingCustom, Refresh,
    Desktop = 200, Tablet, Mobile,
    Close = 403,
    ZoomBase = 1000, PresetBase = 2000, PaddingBase = 3000
};
}

// Owned tool window with real native controls, independent from application UI.
class UIPreviewPanel
{
public:
    UIPreviewPanel(HWND host, HWND trigger, const UIViewport& viewport,
                   const UIPreviewSettings& settings, bool automaticBodyAvailable,
                   std::function<void(UINT)> action, bool refreshAvailable = false);
    ~UIPreviewPanel();
    void toggle();
    using WebStatus = std::function<bool(bool, const std::string&)>;
    using WebFactory = std::function<void(HWND, std::function<void(UINT)>, std::function<std::wstring()>, WebStatus)>;
    void setWebFactory(WebFactory factory) { webFactory = std::move(factory); }
    void close(bool restoreFocus = true);
    void place();
    bool translate(MSG& message);
    HWND modalOwner() const { return window ? window : host; }
private:
    struct Control
    {
        HWND handle = nullptr;
        UINT action = 0;
        bool checkbox = false, selected = false;
        std::wstring hint;
        UIPreviewTransition hover, selection;
    };
    WebFactory webFactory;
    HWND webSurface = nullptr;
    bool webPending = false, webReady = false, webFailed = false;
    bool webStatus(bool ready, const std::string& reason);
    void nativeVisibility(bool visible);
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
    HWND host, trigger, window = nullptr, body = nullptr, tooltip = nullptr, hovered = nullptr;
    const UIViewport& viewport;
    const UIPreviewSettings& settings;
    bool automaticBodyAvailable, expanded = false, open = false, dispatching = false, refreshAvailable;
    bool closing = false, animations = true;
    UIPreviewTransition opacity;
    double scale = 1;
    int offset = 0, wheelRemainder = 0;
    HFONT font = nullptr, headingFont = nullptr, smallFont = nullptr;
    HBRUSH background = nullptr;
    UIPreviewPanelLayout geometry;
    std::vector<Control> controls;
    std::vector<UINT> resolutions;
    std::function<void(UINT)> action;
    HWND add(UINT id, const wchar_t* text, bool checkbox = false, const wchar_t* hint = L"", bool combo = false, bool fixed = false);
    HWND find(UINT id) const;
    void create();
    void sync();
    void arrange();
    void scroll(int delta);
    void ensureVisible(HWND control);
    void dispatch(UINT id, UINT notification);
    void paint(HDC dc, bool content);
    void paintControl(HWND control, HDC dc, bool pressed);
    void paintCombo(const DRAWITEMSTRUCT& item);
    void tick();
    void animateHover(HWND control, bool active);
    int px(int value) const;
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK controlProcedure(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
#endif

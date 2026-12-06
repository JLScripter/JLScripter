#include "std/ui/ui_preview_panel_win32.hpp"
#ifdef _WIN32
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <iostream>

namespace
{
using namespace UIPreviewActions;
constexpr UINT More = 400, Resolution = 401, Padding = 402, ExtraZoom = 404;
constexpr COLORREF panelColor = RGB(18, 18, 25), borderColor = RGB(57, 54, 72);
constexpr COLORREF textColor = RGB(245, 246, 250), mutedColor = RGB(158, 166, 181);
constexpr COLORREF accentColor = RGB(190, 30, 86), hoverColor = RGB(42, 35, 58);

void segment(HDC dc, int x1, int y1, int x2, int y2)
{
    MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2);
}

void rounded(HDC dc, RECT bounds, COLORREF fill, COLORREF stroke, int radius)
{
    const auto pen = CreatePen(PS_SOLID, 1, stroke);
    const auto brush = CreateSolidBrush(fill);
    const auto oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, brush);
    RoundRect(dc, bounds.left, bounds.top, bounds.right, bounds.bottom, radius, radius);
    SelectObject(dc, oldBrush); SelectObject(dc, oldPen);
    DeleteObject(brush); DeleteObject(pen);
}

std::wstring label(HWND control)
{
    wchar_t buffer[256]{};
    GetWindowTextW(control, buffer, 256);
    return buffer;
}
COLORREF blend(COLORREF from, COLORREF to, double progress)
{
    const auto channel=[progress](int a,int b) { return static_cast<BYTE>(std::lround(a+(b-a)*progress)); };
    return RGB(channel(GetRValue(from),GetRValue(to)),channel(GetGValue(from),GetGValue(to)),channel(GetBValue(from),GetBValue(to)));
}
}

int UIPreviewPanel::px(int value) const { return static_cast<int>(std::lround(value * scale)); }

UIPreviewPanel::UIPreviewPanel(HWND owner, HWND anchor, const UIViewport& view,
                             const UIPreviewSettings& options, bool available,
                             std::function<void(UINT)> callback, bool canRefresh)
    : host(owner), trigger(anchor), viewport(view), settings(options),
      automaticBodyAvailable(available), refreshAvailable(canRefresh), action(std::move(callback)) {}

UIPreviewPanel::~UIPreviewPanel()
{
    lifetime.reset();
    if (IsWindow(tooltip)) DestroyWindow(tooltip);
    if (IsWindow(window)) { KillTimer(window, 1); KillTimer(window, 2); DestroyWindow(window); }
    if (font) DeleteObject(font);
    if (headingFont) DeleteObject(headingFont);
    if (smallFont) DeleteObject(smallFont);
    if (background) DeleteObject(background);
}

HWND UIPreviewPanel::find(UINT id) const
{
    const auto found = std::find_if(controls.begin(), controls.end(), [id](const Control& c) { return c.action == id; });
    return found == controls.end() ? nullptr : found->handle;
}

HWND UIPreviewPanel::add(UINT id, const wchar_t* text, bool checkbox, const wchar_t* hint, bool combo, bool fixed)
{
    const DWORD flags = combo ? CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL :
                               checkbox ? BS_AUTOCHECKBOX : BS_OWNERDRAW;
    const auto handle = CreateWindowExW(0, combo ? L"COMBOBOX" : L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | flags, 0, 0, 1, 1, fixed ? window : body,
        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    if (!handle) throw std::runtime_error("UIRendererError: falha ao criar controle do painel de preview.");
    controls.push_back({handle, id, checkbox, false, hint, {}, {}});
    SendMessageW(handle, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    if (combo) { SendMessageW(handle, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(30)); SendMessageW(handle, CB_SETITEMHEIGHT, 0, px(30)); }
    if (!SetWindowSubclass(handle, controlProcedure, 1, reinterpret_cast<DWORD_PTR>(this)))
        throw std::runtime_error("UIRendererError: falha ao preparar controle do painel de preview.");
    return handle;
}

void UIPreviewPanel::create()
{
    if (window) return;
    const auto user = GetModuleHandleW(L"user32.dll");
    using DpiForWindow = UINT (WINAPI*)(HWND);
    DpiForWindow dpi = nullptr;
    const auto address = GetProcAddress(user, "GetDpiForWindow");
    static_assert(sizeof(dpi) == sizeof(address), "Windows procedure pointer ABI");
    std::memcpy(&dpi, &address, sizeof(dpi));
    scale = dpi ? dpi(host) / 96.0 : 1.0;
    BOOL clientAnimations=TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&clientAnimations,0)) animations=clientAnimations!=FALSE;
    const auto makeFont = [&](int size, int weight) {
        return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    };
    font = makeFont(13, FW_NORMAL); headingFont = makeFont(15, FW_SEMIBOLD); smallFont = makeFont(12, FW_NORMAL);
    background = CreateSolidBrush(panelColor);
    static const bool registered = [] {
        WNDCLASSEXW cls{}; cls.cbSize = sizeof(cls); cls.lpfnWndProc = procedure;
        cls.hInstance = GetModuleHandleW(nullptr); cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        cls.style = CS_DROPSHADOW; cls.lpszClassName = L"JLScriptPreviewPanel";
        return RegisterClassExW(&cls) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }();
    if (!registered || !font || !headingFont || !smallFont || !background)
        throw std::runtime_error("UIRendererError: recursos visuais do painel de preview indisponiveis.");
    window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT | (webFactory ? 0 : WS_EX_LAYERED), L"JLScriptPreviewPanel", L"Preview JLScript",
        WS_POPUP | WS_CLIPCHILDREN, 0, 0, 400, 846, host, nullptr, GetModuleHandleW(nullptr), this);
    if (!window) throw std::runtime_error("UIRendererError: nao foi possivel abrir o painel de preview.");
    body = CreateWindowExW(WS_EX_CONTROLPARENT, L"JLScriptPreviewPanel", L"Opções de preview",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 400, 710, window, nullptr, GetModuleHandleW(nullptr), this);
    if (!body) throw std::runtime_error("UIRendererError: nao foi possivel criar o conteudo do painel de preview.");
    controls.reserve(32);
    add(Close, L"Fechar painel", false, L"Fechar painel (Esc)", false, true);
    add(Body, automaticBodyAvailable ? L"Body automático" : L"Body explícito (código)", true,
        L"O body automático envolve os elementos sem alterar seu arquivo. Um body explícito não é removido.");
    add(Background, L"Fundo branco padrão", true, L"Default do documento. O estilo escrito no seu código continua tendo prioridade.");
    add(Margin, L"Margem padrão (8px)", true, L"Margem externa padrão do body; não altera seu padding nem estilos explícitos.");
    add(Desktop, L"Desktop"); add(Tablet, L"Tablet"); add(Mobile, L"Celular"); add(Custom, L"Personalizado");
    add(Resolution, L"Resolução", false, L"Dimensões lógicas da viewport. O zoom só altera a apresentação.", true);
    add(Portrait, L"Retrato"); add(Landscape, L"Paisagem");
    add(ZoomBase + 50, L"50%"); add(ZoomBase + 75, L"75%"); add(ZoomBase + 100, L"100%"); add(Fit, L"Ajustar à janela");
    add(Size, L"Mostrar tamanho da viewport", true, L"Exibe largura, altura e escala, sem fazer parte da sua aplicação.");
    add(Grid, L"Mostrar grade (grid)", true, L"Guia visual do preview: não recebe cliques nem desloca elementos.");
    add(More, L"Mais opções");
    add(Padding, L"Padding", false, L"Padding padrão do body; regras do seu código continuam tendo prioridade.", true);
    add(ResetStyles, L"Resetar estilos padrão", true);
    add(Frame, L"Mostrar moldura", true); add(Safe, L"Mostrar área segura genérica", true);
    add(ExtraZoom, L"Outros níveis de zoom", false, L"Zoom de 125% ou 150%.", true);
    add(Refresh, L"Atualizar", false, refreshAvailable ?
        L"F5: relê o arquivo salvo e reinicia o programa. Variáveis e efeitos do código são reiniciados; viewport e zoom são mantidos." :
        L"Disponível ao executar um arquivo .jls. Trechos do REPL não têm arquivo para recarregar.", false, true);
    EnableWindow(find(Refresh), refreshAvailable);
    add(Reset, L"Restaurar", false, L"Restaura o preview sem modificar os arquivos ou estilos da aplicação.", false, true);
    tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                             CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, window, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (tooltip)
    {
        SendMessageW(tooltip, TTM_SETMAXTIPWIDTH, 0, px(320));
        for (auto& control : controls) if (!control.hint.empty())
        {
            TOOLINFOW info{}; info.cbSize = sizeof(info); info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            info.hwnd = window; info.uId = reinterpret_cast<UINT_PTR>(control.handle); info.lpszText = control.hint.data();
            SendMessageW(tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        }
    }
}

void UIPreviewPanel::toggle()
{
    if (open) { close(); return; }
    const bool first = !window;
    create(); closing=false; open = true; offset = 0; place();
    if (first && webFactory) {
        animations = false;
        webPending = true;
        nativeVisibility(false);
        webSurface = CreateWindowExW(0, L"JLScriptPreviewPanel", L"Preview Studio Web",
            WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, geometry.width, geometry.height,
            window, nullptr, GetModuleHandleW(nullptr), this);
        if (!webSurface) { webStatus(false, "CreateWindowExW: " + std::to_string(GetLastError())); }
        else {
        ShowWindow(window, SW_SHOW);
        ShowWindow(webSurface, SW_SHOW);
        std::cerr << "[Preview Studio] Iniciando painel HTML (WebView2 dedicado)" << std::endl;
        auto weak = std::weak_ptr<int>(lifetime);
        try { webFactory(webSurface, [this, weak](UINT id) {
            if (!weak.lock() || !open || !webReady) return;
            if (id == Close) { close(); return; }
            if (id == Body && !automaticBodyAvailable) return;
            dispatch(id, BN_CLICKED);
        }, [this, weak]() -> std::wstring {
            if (!weak.lock()) return L"{}";
            std::wstring s = L"{";
            auto add = [&](const wchar_t* key, int value) { if(s.size()>1) s+=L","; s+=L"\""+std::wstring(key)+L"\":"+std::to_wstring(value); };
            add(L"device", viewport.automatic || viewport.device==UIDevice::Desktop ? Desktop : viewport.device==UIDevice::Tablet ? Tablet : viewport.device==UIDevice::Mobile ? Mobile : Custom);
            add(L"width",viewport.width); add(L"height",viewport.height); add(L"zoom",static_cast<int>(std::lround(viewport.zoom*100))); add(L"fit",viewport.fit);
            add(L"body",settings.automaticBody); add(L"available",automaticBodyAvailable); add(L"background",settings.defaultBackground); add(L"margin",settings.defaultMargin&&!settings.resetDefaults);
            add(L"grid",settings.showGrid); add(L"safe",settings.showSafeArea); add(L"size",settings.showSize); add(L"frame",settings.showFrame); add(L"resetStyles",settings.resetDefaults); add(L"padding",settings.bodyPadding); add(L"refresh",refreshAvailable); add(L"auto",viewport.automatic);
            s+=L",\"presets\":["; bool firstPreset=true;
            const auto& presets=UIViewport::presets();
            for(size_t i=0;i<presets.size();++i) if(presets[i].device==viewport.device) {
                if (!firstPreset) s += L",";
                firstPreset = false;
                s+=L"["+std::to_wstring(PresetBase+i)+L","+std::to_wstring(presets[i].width)+L","+std::to_wstring(presets[i].height)+L"]";
            }
            return s+L"]}";
        }, [this, weak](bool ready, const std::string& reason) {
            return weak.lock() ? webStatus(ready, reason) : false;
        }); } catch (const std::exception& e) { webStatus(false, e.what()); }
        catch (...) { webStatus(false, "exception during WebView2 setup"); }
        }
    }
    opacity.target(0,GetTickCount64(),0); opacity.target(1,GetTickCount64(),animations?160:0);
    if (!webFactory) SetLayeredWindowAttributes(window,0,animations?1:255,LWA_ALPHA);
    ShowWindow(window, SW_SHOW);
    if (webSurface && (webPending || webReady)) ShowWindow(webSurface, SW_SHOW);
    SetForegroundWindow(window);
    if (!webPending && !webReady) SetFocus(find(Close));
    if (animations) SetTimer(window,1,16,nullptr);
}

void UIPreviewPanel::nativeVisibility(bool visible)
{
    if (body) ShowWindow(body, visible ? SW_SHOW : SW_HIDE);
    for (const auto& c : controls) if (GetParent(c.handle) == window)
        ShowWindow(c.handle, visible ? SW_SHOW : SW_HIDE);
}

bool UIPreviewPanel::webStatus(bool ready, const std::string& reason)
{
    if (webFailed || (!webPending && !webReady)) return false;
    webPending = false;
    webReady = ready;
    webFailed = !ready;
    const std::string message = ready ? "[Preview Studio] WebView2 HTML pronto" :
        "[Preview Studio] Fallback nativo: " + reason;
    std::cerr << message << std::endl;
    OutputDebugStringA((message + "\n").c_str());
    if (webSurface) ShowWindow(webSurface, ready && open ? SW_SHOW : SW_HIDE);
    nativeVisibility(!ready);
    if (open) { if (!ready) offset = 0; place(); if (!ready) SetFocus(find(Close)); }
    return ready;
}

void UIPreviewPanel::close(bool restoreFocus)
{
    if (restoreFocus && open && animations && !closing)
    {
        closing=true; opacity.target(0,GetTickCount64(),120); SetTimer(window,1,16,nullptr); return;
    }
    closing=false;
    open = false;
    if (webSurface) ShowWindow(webSurface, SW_HIDE);
    if (IsWindow(window)) ShowWindow(window, SW_HIDE);
    if (restoreFocus && IsWindow(trigger)) { SetForegroundWindow(host); SetFocus(trigger); }
}

void UIPreviewPanel::place()
{
    if (!window || !open) return;
    RECT client{}; GetClientRect(host, &client);
    geometry = UIPreviewPanelLayout::fit(client.right, client.bottom, scale, expanded);
    offset = geometry.clampScroll(offset);
    POINT anchor{geometry.x, geometry.y}; ClientToScreen(host, &anchor);
    SetWindowPos(window, nullptr, anchor.x, anchor.y, geometry.width, geometry.height, SWP_NOZORDER | SWP_NOACTIVATE);
    const auto region = CreateRoundRectRgn(0, 0, geometry.width + 1, geometry.height + 1, px(24), px(24));
    if (region && !SetWindowRgn(window, region, TRUE)) DeleteObject(region);
    if (webPending || webReady) {
        if (webSurface) SetWindowPos(webSurface, HWND_TOP, 0, 0, geometry.width, geometry.height, SWP_NOACTIVATE);
        return;
    }
    MoveWindow(body, 1, geometry.header, std::max(1, geometry.width - 2), geometry.bodyHeight, TRUE);
    sync(); arrange();
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void UIPreviewPanel::sync()
{
    using namespace UIPreviewActions;
    for (auto& control : controls)
    {
        bool selected = false;
        switch (control.action)
        {
        case Body: selected = settings.automaticBody; EnableWindow(control.handle, automaticBodyAvailable); break;
        case Background: selected = settings.defaultBackground; break;
        case Margin: selected = settings.defaultMargin && !settings.resetDefaults; break;
        case ResetStyles: selected = settings.resetDefaults; break;
        case Frame: selected = settings.showFrame; break;
        case Size: selected = settings.showSize; break;
        case Safe: selected = settings.showSafeArea; break;
        case Grid: selected = settings.showGrid; break;
        case Desktop: selected = viewport.automatic || viewport.device == UIDevice::Desktop; break;
        case Tablet: selected = !viewport.automatic && viewport.device == UIDevice::Tablet; break;
        case Mobile: selected = !viewport.automatic && viewport.device == UIDevice::Mobile; break;
        case Custom: selected = !viewport.automatic && viewport.device == UIDevice::Unspecified; break;
        case Portrait: selected = viewport.width <= viewport.height; break;
        case Landscape: selected = viewport.width > viewport.height; break;
        case Fit: selected = viewport.fit; break;
        case More: selected = expanded; break;
        default:
            if (control.action >= ZoomBase && control.action <= ZoomBase + 150)
                selected = !viewport.fit && std::abs(viewport.zoom - (control.action - ZoomBase) / 100.0) < 0.001;
        }
        if (control.selected!=selected) { control.selection.target(selected?1:0,GetTickCount64(),animations?130:0); SetTimer(window,1,16,nullptr); }
        control.selected = selected;
        if (control.checkbox) SendMessageW(control.handle, BM_SETCHECK, selected ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    const auto combo = find(Resolution);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0); resolutions.clear();
    const auto option = [&](const std::wstring& text, UINT command) {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str())); resolutions.push_back(command);
    };
    option(L"Automático — acompanha a janela", Auto);
    int selected = viewport.automatic ? 0 : -1;
    const auto& presets = UIViewport::presets();
    for (size_t i = 0; i < presets.size(); ++i) if (presets[i].device == viewport.device)
    {
        const auto& preset = presets[i];
        option(std::to_wstring(preset.width) + L" × " + std::to_wstring(preset.height), PresetBase + static_cast<UINT>(i));
        if (!viewport.automatic && preset.width == viewport.width && preset.height == viewport.height)
            selected = static_cast<int>(resolutions.size()) - 1;
    }
    if (selected < 0)
    {
        option(std::to_wstring(viewport.width) + L" × " + std::to_wstring(viewport.height) + L" (atual)", 0);
        selected = static_cast<int>(resolutions.size()) - 1;
    }
    SendMessageW(combo, CB_SETCURSEL, selected, 0);
    const auto padding = find(Padding); SendMessageW(padding, CB_RESETCONTENT, 0, 0);
    int chosen = 4, index = 0;
    for (const int value : {0, 8, 16, 24})
    {
        const auto text = L"Padding do body: " + std::to_wstring(value) + L" px";
        SendMessageW(padding, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
        if (settings.bodyPadding == value) chosen = index;
        ++index;
    }
    const auto custom = L"Personalizado (" + std::to_wstring(settings.bodyPadding) + L" px)...";
    SendMessageW(padding, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(custom.c_str()));
    SendMessageW(padding, CB_SETCURSEL, chosen, 0);
    const auto extra = find(ExtraZoom); SendMessageW(extra, CB_RESETCONTENT, 0, 0);
    for (const auto* text : {L"Outros níveis de zoom...", L"125%", L"150%"}) SendMessageW(extra, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text));
    SendMessageW(extra, CB_SETCURSEL, !viewport.fit && viewport.zoom == 1.25 ? 1 : !viewport.fit && viewport.zoom == 1.5 ? 2 : 0, 0);
}

void UIPreviewPanel::arrange()
{
    const int left = px(16), width = std::max(1, geometry.width - px(32));
    const auto move = [&](UINT id, int x, int y, int w, int h, bool fixed = false) {
        const bool combo = id == Resolution || id == Padding || id == ExtraZoom;
        MoveWindow(find(id), x, fixed ? y : px(y) - offset, std::max(1,w), px(h) + (combo ? px(180) : 0), TRUE);
    };
    const int half = (width - px(8))/2;
    move(Close, geometry.width-px(42), px(9), px(32), 32, true);
    const int footerY = geometry.height-geometry.footer+px(8);
    move(Refresh,left,footerY,half,34,true);
    move(Reset,left+half+px(8),footerY,width-half-px(8),34,true);
    move(Body,left,34,width,26); move(Background,left,62,width,26); move(Margin,left,90,width,26);
    move(Padding,left,120,width,30);
    const UINT devices[]={Desktop,Tablet,Mobile,Custom};
    const UINT zooms[]={ZoomBase+50,ZoomBase+75,ZoomBase+100,Fit};
    for(int i=0;i<4;++i) {
        const int x=left+(i%2)*(half+px(8));
        const int w=i%2?width-half-px(8):half;
        move(devices[i],x,190+(i/2)*36,w,32);
        move(zooms[i],x,396+(i/2)*36,w,32);
    }
    move(Resolution,left,264,width,32);
    move(Portrait,left,330,half,32); move(Landscape,left+half+px(8),330,width-half-px(8),32);
    move(Size,left,504,width,26); move(Grid,left,532,width,26); move(Safe,left,560,width,26);
    move(More,left,592,width,32);
    move(ResetStyles,left,630,width,26); move(Frame,left,658,width,26); move(ExtraZoom,left,688,width,32);
    for(const UINT id:std::initializer_list<UINT>{ResetStyles,Frame,ExtraZoom}) ShowWindow(find(id),expanded?SW_SHOW:SW_HIDE);

}

void UIPreviewPanel::scroll(int delta)
{
    const int next = geometry.clampScroll(offset + delta);
    if (next == offset) return;
    offset = next; arrange(); RedrawWindow(body, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void UIPreviewPanel::ensureVisible(HWND control)
{
    if (GetParent(control) != body) return;
    RECT rect{}; GetWindowRect(control, &rect);
    MapWindowPoints(nullptr, body, reinterpret_cast<POINT*>(&rect), 2);
    if (rect.top < 0) scroll(rect.top - px(8));
    else if (rect.bottom > geometry.bodyHeight) scroll(rect.bottom - geometry.bodyHeight + px(8));
}

bool UIPreviewPanel::translate(MSG& message)
{
    if (!open || (message.hwnd != window && !IsChild(window, message.hwnd))) return false;
    if (webPending || webReady) return false; // Chromium owns keyboard and focus.
    if (message.message == WM_KEYDOWN)
    {
        if (message.wParam == VK_ESCAPE) { close(); return true; }
        if (message.wParam == VK_NEXT || message.wParam == VK_PRIOR)
        { scroll((message.wParam == VK_NEXT ? 1 : -1) * std::max(1, geometry.bodyHeight - px(40))); return true; }
    }
    return IsDialogMessageW(window, &message) != FALSE;
}

void UIPreviewPanel::dispatch(UINT id, UINT notification)
{
    if (closing || (notification != BN_CLICKED && notification != CBN_SELCHANGE)) return;
    if (id == Close) { close(); return; }
    if (id == More) { expanded = !expanded; place(); ensureVisible(find(More)); return; }
    if (id == Resolution && notification == CBN_SELCHANGE)
    {
        const auto selected = SendMessageW(find(id), CB_GETCURSEL, 0, 0);
        if (selected < 0 || static_cast<size_t>(selected) >= resolutions.size()) return;
        id = resolutions[static_cast<size_t>(selected)];
    }
    else if (id == Padding && notification == CBN_SELCHANGE)
    {
        const auto selected = SendMessageW(find(id), CB_GETCURSEL, 0, 0);
        const UINT values[] = {0, 8, 16, 24};
        if (selected < 0 || selected > 4) return;
        id = selected == 4 ? PaddingCustom : PaddingBase + values[selected];
    }
    else if (id == ExtraZoom && notification == CBN_SELCHANGE)
    {
        const auto selected = SendMessageW(find(id), CB_GETCURSEL, 0, 0);
        if (selected < 1 || selected > 2) return;
        id = ZoomBase + (selected == 1 ? 125 : 150);
    }
    if (!id) return;
    dispatching = true;
    try { action(id); }
    catch (...) { dispatching = false; throw; }
    dispatching = false;
    if (id == Reset) { offset = 0; expanded = false; }
    place();
}

void UIPreviewPanel::paintControl(HWND handle, HDC dc, bool pressed)
{
    const auto found = std::find_if(controls.begin(), controls.end(), [handle](const Control& c) { return c.handle == handle; });
    if (found == controls.end()) return;
    RECT area{}; GetClientRect(handle, &area); FillRect(dc, &area, background);
    const bool enabled = IsWindowEnabled(handle), focused = GetFocus() == handle;
    const bool combo = found->action == Resolution || found->action == Padding || found->action == ExtraZoom;
    const bool small = combo || (found->action >= Desktop && found->action <= Mobile) || found->action == Custom ||
                       found->action >= ZoomBase || found->action == Fit || found->action == More;
    const auto oldFont = SelectObject(dc, small ? smallFont : font);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, enabled ? textColor : mutedColor);
    auto text = label(handle);
    if (combo)
    {
        const auto selected = SendMessageW(handle, CB_GETCURSEL, 0, 0);
        wchar_t buffer[256]{};
        if (selected >= 0) SendMessageW(handle, CB_GETLBTEXT, selected, reinterpret_cast<LPARAM>(buffer));
        text = buffer;
    }
    if (found->checkbox)
    {
        RECT box{0, (area.bottom - px(19)) / 2, px(19), (area.bottom + px(19)) / 2};
        const double selected=enabled?found->selection.sample(GetTickCount64()):0;
        rounded(dc, box, blend(panelColor,accentColor,selected), blend(RGB(109,118,135),accentColor,selected), px(12));
        if (found->selected)
        {
            const auto pen = CreatePen(PS_SOLID, std::max(1, px(2)), enabled ? RGB(255, 255, 255) : mutedColor);
            const auto old = SelectObject(dc, pen);
            segment(dc, px(5), box.top + px(9), px(10), box.top + px(13)); segment(dc, px(10), box.top + px(13), px(15), box.top + px(5));
            SelectObject(dc, old); DeleteObject(pen);
        }
        RECT content = area; content.left += px(30); content.right -= found->hint.empty() ? 0 : px(25);
        DrawTextW(dc, text.c_str(), -1, &content, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (!found->hint.empty())
        {
            const auto pen = CreatePen(PS_SOLID, 1, mutedColor); const auto oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            const int x = area.right - px(16), y = area.bottom / 2;
            Ellipse(dc, x - px(7), y - px(7), x + px(7), y + px(7));
            RECT info{x - px(4), y - px(8), x + px(4), y + px(8)};
            SetTextColor(dc, mutedColor); DrawTextW(dc, L"i", 1, &info, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, oldBrush); SelectObject(dc, oldPen); DeleteObject(pen);
        }
    }
    else if (found->action == Close)
    {
        const auto pen = CreatePen(PS_SOLID, std::max(1, px(2)), textColor); const auto old = SelectObject(dc, pen);
        segment(dc, px(10), px(10), px(22), px(22)); segment(dc, px(22), px(10), px(10), px(22));
        SelectObject(dc, old); DeleteObject(pen);
    }
    else
    {
        const bool more = found->action == More;
        RECT bounds = area; InflateRect(&bounds, -px(pressed?2:1), -px(pressed?2:1));
        const auto hover=found->hover.sample(GetTickCount64()), selection=found->selection.sample(GetTickCount64());
        if (!more) rounded(dc, bounds, blend(blend(panelColor,hoverColor,pressed?1:hover),accentColor,selection),
                           blend(blend(borderColor,mutedColor,hover),accentColor,selection), px(10));
        RECT content = area;
        if (combo || more) { content.left += px(12); content.right -= px(30); }
        const bool device = (found->action >= Desktop && found->action <= Mobile) || found->action == Custom;
        if (device || found->action == Reset || found->action == Refresh) content.left += px(22);
        if (device) {
            const int x=px(10), y=area.bottom/2, w=px(found->action==Desktop?17:found->action==Tablet?12:found->action==Custom?16:8), h=px((found->action==Desktop || found->action==Custom)?10:16);
            auto pen=CreatePen(PS_SOLID,std::max(1,px(1)),textColor); auto old=SelectObject(dc,pen), brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
            RoundRect(dc,x,y-h/2,x+w,y+h/2,px(3),px(3));
            if(found->action==Desktop) { segment(dc,x+w/2,y+h/2,x+w/2,y+h/2+px(4)); segment(dc,x+px(4),y+h/2+px(4),x+w-px(4),y+h/2+px(4)); }
            SelectObject(dc,brush); SelectObject(dc,old); DeleteObject(pen);
        }
        DrawTextW(dc, text.c_str(), -1, &content, (combo || more ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (combo || more)
        {
            const auto pen = CreatePen(PS_SOLID, std::max(1, px(1)), mutedColor); const auto old = SelectObject(dc, pen);
            const int x = area.right - px(15), y = area.bottom / 2;
            const int direction = more && expanded ? -1 : 1;
            segment(dc, x - px(4), y - direction * px(2), x, y + direction * px(2)); segment(dc, x, y + direction * px(2), x + px(4), y - direction * px(2));
            SelectObject(dc, old); DeleteObject(pen);
        }
        if (found->action == Reset || found->action == Refresh)
        {
            const auto pen = CreatePen(PS_SOLID, std::max(1, px(2)), textColor); const auto old = SelectObject(dc, pen), brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            const int x = px(15), y = area.bottom / 2;
            Arc(dc, x - px(7), y - px(7), x + px(7), y + px(7), x - px(6), y - px(5), x, y - px(8));
            segment(dc, x - px(7), y - px(10), x - px(7), y - px(3)); segment(dc, x - px(7), y - px(3), x, y - px(3));
            SelectObject(dc, brush); SelectObject(dc, old); DeleteObject(pen);
        }
    }
    if (focused) { RECT focus = area; InflateRect(&focus, -px(3), -px(3)); DrawFocusRect(dc, &focus); }
    SelectObject(dc, oldFont);
}

void UIPreviewPanel::paintCombo(const DRAWITEMSTRUCT& item)
{
    if (item.itemID == static_cast<UINT>(-1)) return;
    wchar_t text[256]{}; SendMessageW(item.hwndItem, CB_GETLBTEXT, item.itemID, reinterpret_cast<LPARAM>(text));
    const auto brush = CreateSolidBrush(item.itemState & ODS_SELECTED ? accentColor : panelColor);
    FillRect(item.hDC, &item.rcItem, brush); DeleteObject(brush);
    const auto old = SelectObject(item.hDC, smallFont); SetTextColor(item.hDC, textColor); SetBkMode(item.hDC, TRANSPARENT);
    RECT area = item.rcItem; area.left += px(10);
    DrawTextW(item.hDC, text, -1, &area, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(item.hDC, old);
}

void UIPreviewPanel::paint(HDC dc, bool content)
{
    RECT area{}; GetClientRect(content ? body : window, &area); FillRect(dc, &area, background);
    const auto oldFont = SelectObject(dc, headingFont); SetBkMode(dc, TRANSPARENT);
    const auto text = [&](int x, int y, const wchar_t* value, COLORREF color) {
        
        SetTextColor(dc, color); RECT bounds{px(x), px(y) - (content ? offset : 0), area.right - px(22), px(y + 28) - (content ? offset : 0)};
        DrawTextW(dc, value, -1, &bounds, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    };
    const auto rule = [&](int y) {
        
        const auto pen = CreatePen(PS_SOLID, 1, borderColor); const auto old = SelectObject(dc, pen);
        segment(dc, px(16), px(y) - (content ? offset : 0), area.right - px(16), px(y) - (content ? offset : 0));
        SelectObject(dc, old); DeleteObject(pen);
    };
    const auto icon = [&](int y, int kind, COLORREF color) {
        
        const int x = px(24), top = px(y + 6) - (content ? offset : 0), unit = px(18);
        const auto pen = CreatePen(PS_SOLID, std::max(1, px(2)), color);
        const auto old = SelectObject(dc, pen), brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        if (kind == 0) { Rectangle(dc, x + 2, top, x + unit - 2, top + unit); segment(dc, x + 5, top + px(6), x + unit - 5, top + px(6)); segment(dc, x + 5, top + px(11), x + unit - 5, top + px(11)); }
        else if (kind == 1) { RoundRect(dc, x, top, x + unit + px(3), top + px(13), px(3), px(3)); segment(dc, x + px(10), top + px(14), x + px(10), top + px(18)); segment(dc, x + px(5), top + px(18), x + px(15), top + px(18)); }
        else if (kind == 2) { Arc(dc, x, top, x + unit, top + unit, x + unit, top + px(7), x, top + px(7)); segment(dc, x + unit, top, x + unit, top + px(7)); segment(dc, x + unit, top + px(7), x + px(12), top + px(7)); }
        else if (kind == 3) { Ellipse(dc, x, top, x + px(13), top + px(13)); segment(dc, x + px(11), top + px(11), x + px(19), top + px(19)); }
        else { Ellipse(dc, x, top + px(4), x + px(22), top + px(16)); Ellipse(dc, x + px(8), top + px(7), x + px(14), top + px(13)); }
        SelectObject(dc, brush); SelectObject(dc, old); DeleteObject(pen);
    };
    if (!content)
    {
        rounded(dc, {0, 0, area.right, area.bottom}, panelColor, borderColor, px(24));
        text(58, 10, webFailed ? L"Preview (fallback nativo)" : L"Configurações do preview", textColor); icon(10, 1, accentColor);
        const auto pen = CreatePen(PS_SOLID, 1, borderColor); const auto old = SelectObject(dc, pen);
        segment(dc, 0, geometry.header - 1, area.right, geometry.header - 1);
        segment(dc, px(22), geometry.height - geometry.footer, area.right - px(22), geometry.height - geometry.footer);
        SelectObject(dc, old); DeleteObject(pen);
    }
    else
    {
        text(52, 4, L"Documento", textColor); icon(4, 0, mutedColor); rule(158);
        text(52, 162, L"Dispositivo", textColor); icon(162, 1, mutedColor);
        text(52, 302, L"Orientação", textColor); icon(302, 2, mutedColor);
        text(52, 366, L"Zoom", textColor); icon(366, 3, mutedColor);
        rule(466); text(52, 472, L"Visualização", textColor); icon(472, 4, mutedColor);
        if (geometry.scrollLimit() > 0)
        {
            const int thumb = std::max(px(22), geometry.bodyHeight * geometry.bodyHeight / geometry.contentHeight);
            const int top = offset * std::max(0, geometry.bodyHeight - thumb) / geometry.scrollLimit();
            rounded(dc, {area.right - px(7), top, area.right - px(3), top + thumb}, RGB(98, 106, 123), RGB(98, 106, 123), px(4));
        }
    }
    SelectObject(dc, oldFont);
}

void UIPreviewPanel::animateHover(HWND handle, bool active)
{
    const auto found=std::find_if(controls.begin(),controls.end(),[handle](const Control& c){return c.handle==handle;});
    if(found==controls.end()) return;
    found->hover.target(active?1:0,GetTickCount64(),animations?110:0);
    InvalidateRect(handle,nullptr,FALSE);
    if(open) SetTimer(window,1,16,nullptr);
}

void UIPreviewPanel::tick()
{
    if(!open) { KillTimer(window,1); return; }
    const auto now=GetTickCount64();
    const auto alpha=opacity.sample(now);
    SetLayeredWindowAttributes(window,0,static_cast<BYTE>(std::lround(alpha*255)),LWA_ALPHA);
    if(closing && !opacity.active())
    {
        closing=false; open=false; KillTimer(window,1); ShowWindow(window,SW_HIDE);
        if(IsWindow(trigger)) { SetForegroundWindow(host); SetFocus(trigger); }
        return;
    }
    bool pending=opacity.active();
    for(auto& control:controls)
    {
        const bool moving=control.hover.active() || control.selection.active();
        control.hover.sample(now); control.selection.sample(now);
        if(moving) InvalidateRect(control.handle,nullptr,FALSE);
        pending|=control.hover.active() || control.selection.active();
    }
    if(!pending) KillTimer(window,1);
}

LRESULT CALLBACK UIPreviewPanel::controlProcedure(HWND handle, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    auto& panel = *reinterpret_cast<UIPreviewPanel*>(data);
    if (message == WM_PAINT || message == WM_PRINTCLIENT)
    {
        PAINTSTRUCT paint{}; HDC dc = message == WM_PAINT ? BeginPaint(handle, &paint) : reinterpret_cast<HDC>(wp);
        panel.paintControl(handle, dc, (SendMessageW(handle, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0);
        if (message == WM_PAINT) EndPaint(handle, &paint);
        return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_MOUSEWHEEL) return SendMessageW(panel.window, message, wp, lp);
    if (message == WM_MOUSEMOVE && panel.hovered != handle)
    {
        const auto previous = panel.hovered; panel.hovered = handle;
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, handle, 0}; TrackMouseEvent(&tracking);
        if (previous) panel.animateHover(previous,false);
        panel.animateHover(handle,true);
    }
    if (message == WM_MOUSELEAVE && panel.hovered == handle)
    { panel.hovered = nullptr; panel.animateHover(handle,false); }
    const auto result = DefSubclassProc(handle, message, wp, lp);
    if (message == WM_SETFOCUS) panel.ensureVisible(handle);
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == BM_SETCHECK || message == BM_SETSTATE ||
        message == CB_SETCURSEL || message == WM_ENABLE) InvalidateRect(handle, nullptr, FALSE);
    return result;
}

LRESULT CALLBACK UIPreviewPanel::procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_NCCREATE)
    {
        SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
        return DefWindowProcW(handle, message, wp, lp);
    }
    auto* panel = reinterpret_cast<UIPreviewPanel*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
    if (!panel) return DefWindowProcW(handle, message, wp, lp);
    if (message==WM_TIMER && wp==1) { panel->tick(); return 0; }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint{}; const auto dc = BeginPaint(handle, &paint);
        if (handle == panel->webSurface || ((panel->webPending || panel->webReady) && handle == panel->window)) {
            RECT r{}; GetClientRect(handle, &r); FillRect(dc, &r, panel->background);
            if (panel->webPending) {
                SetTextColor(dc, textColor); SetBkMode(dc, TRANSPARENT);
                auto old = SelectObject(dc, panel->font);
                DrawTextW(dc, L"Carregando Preview Studio...", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dc, old);
            }
        } else panel->paint(dc, handle == panel->body);
        EndPaint(handle, &paint); return 0;
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLORBTN || message == WM_CTLCOLORLISTBOX)
    {
        SetTextColor(reinterpret_cast<HDC>(wp), textColor); SetBkColor(reinterpret_cast<HDC>(wp), panelColor);
        return reinterpret_cast<LRESULT>(panel->background);
    }
    if (message == WM_COMMAND)
    {
        if (panel->webPending || panel->webReady) return 0;
        try { panel->dispatch(LOWORD(wp), HIWORD(wp)); }
        catch (const std::exception&) { panel->close(); MessageBoxW(panel->host, L"Não foi possível aplicar a opção do preview.", L"JLScript Preview", MB_OK | MB_ICONERROR); }
        return 0;
    }
    if (message == WM_MEASUREITEM) { reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = panel->px(30); return TRUE; }
    if (message == WM_DRAWITEM)
    {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (item.CtlType == ODT_COMBOBOX) panel->paintCombo(item);
        else panel->paintControl(item.hwndItem, item.hDC, (item.itemState & ODS_SELECTED) != 0);
        return TRUE;
    }
    if (message == WM_MOUSEWHEEL)
    {
        panel->wheelRemainder += static_cast<short>(HIWORD(wp));
        const int steps = panel->wheelRemainder / WHEEL_DELTA;
        panel->wheelRemainder %= WHEEL_DELTA; panel->scroll(-steps * panel->px(72)); return 0;
    }
    if (message == WM_LBUTTONDOWN && handle == panel->body && LOWORD(lp) >= panel->geometry.width - panel->px(12))
    {
        const int target = HIWORD(lp) * panel->geometry.scrollLimit() / std::max(1, panel->geometry.bodyHeight);
        panel->scroll(target - panel->offset); return 0;
    }
    if (message == WM_ACTIVATE && handle == panel->window && LOWORD(wp) == WA_INACTIVE && !panel->dispatching)
    {
        const HWND next = reinterpret_cast<HWND>(lp);
        if (next == panel->host)
        {
            POINT cursor{}; RECT trigger{}; GetCursorPos(&cursor); GetClientRect(panel->trigger, &trigger);
            ScreenToClient(panel->trigger, &cursor);
            if (PtInRect(&trigger, cursor)) return 0;
        }
        if (!next || (next != panel->window && !IsChild(panel->window, next))) panel->close(false);
        return 0;
    }
    if (message == WM_CLOSE) { panel->close(); return 0; }
    return DefWindowProcW(handle, message, wp, lp);
}
#endif

#include "std/ui/ui_preview_win32.hpp"
#include "std/ui/ui_preview_panel_win32.hpp"
#ifdef _WIN32
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <optional>
#include <string>

namespace {
constexpr UINT previewButtonId=0x7f00;
using namespace UIPreviewActions;
struct NumericDialog {
    HWND edits[2]{}, error=nullptr; int count=1,min=0,max=10000;
    bool accepted=false; int values[2]{};
};
LRESULT CALLBACK numericProc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    auto* state=reinterpret_cast<NumericDialog*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) { SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams)); return TRUE; }
    if(message==WM_COMMAND && state) {
        if(LOWORD(wp)==IDOK) {
            for(int i=0;i<state->count;++i) {
                wchar_t input[32]{}; GetWindowTextW(state->edits[i],input,32); wchar_t* end=nullptr;
                const long value=std::wcstol(input,&end,10);
                if(!*input || !end || *end || value<state->min || value>state->max) {
                    const auto hint=L"Use valores entre "+std::to_wstring(state->min)+L" e "+std::to_wstring(state->max)+L".";
                    SetWindowTextW(state->error,hint.c_str()); return 0;
                }
                state->values[i]=static_cast<int>(value);
            }
            state->accepted=true; DestroyWindow(window); return 0;
        }
        if(LOWORD(wp)==IDCANCEL) { DestroyWindow(window); return 0; }
    }
    return DefWindowProcW(window,message,wp,lp);
}
bool numbers(HWND owner,const wchar_t* title,NumericDialog& state)
{
    static const bool registered=[] {
        WNDCLASSW cls{}; cls.lpfnWndProc=numericProc; cls.hInstance=GetModuleHandleW(nullptr);
        cls.lpszClassName=L"JLScriptPreviewNumbers"; cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
        return RegisterClassW(&cls)!=0 || GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
    }();
    if(!registered) return false;
    RECT parent{}; GetWindowRect(owner,&parent);
    HWND window=CreateWindowExW(WS_EX_DLGMODALFRAME,L"JLScriptPreviewNumbers",title,WS_CAPTION|WS_SYSMENU|WS_POPUP,
                                parent.left+40,parent.top+60,340,210,owner,nullptr,GetModuleHandleW(nullptr),&state);
    if(!window) return false;
    const auto control=[&](const wchar_t* type,const wchar_t* text,DWORD flags,int x,int y,int w,int h,int id) {
        HWND result=CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|flags,x,y,w,h,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
        SendMessageW(result,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE); return result;
    };
    for(int i=0;i<state.count;++i) {
        control(L"STATIC",state.count==1?L"Padding (px)":i==0?L"Largura (px)":L"Altura (px)",0,16,16+i*34,100,24,0);
        state.edits[i]=control(L"EDIT",std::to_wstring(state.values[i]).c_str(),WS_BORDER|WS_TABSTOP|ES_NUMBER,125,14+i*34,174,25,10+i);
    }
    state.error=control(L"STATIC",L"",0,16,88,300,24,0);
    control(L"BUTTON",L"Aplicar",WS_TABSTOP|BS_DEFPUSHBUTTON,125,126,84,28,IDOK);
    control(L"BUTTON",L"Cancelar",WS_TABSTOP,215,126,84,28,IDCANCEL);
    EnableWindow(owner,FALSE); ShowWindow(window,SW_SHOW); SetFocus(state.edits[0]);
    MSG message{};
    while(IsWindow(window)) {
        const BOOL result=GetMessageW(&message,nullptr,0,0); if(result<=0) break;
        if(!IsDialogMessageW(window,&message)) { TranslateMessage(&message); DispatchMessageW(&message); }
    }
    if(IsWindow(window)) DestroyWindow(window);
    EnableWindow(owner,TRUE); SetForegroundWindow(owner);
    return state.accepted;
}
void line(HDC dc,int x1,int y1,int x2,int y2) { MoveToEx(dc,x1,y1,nullptr); LineTo(dc,x2,y2); }
}
LRESULT CALLBACK UIPreviewChrome::overlayProc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    auto* chrome=reinterpret_cast<UIPreviewChrome*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE) { SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams)); return TRUE; }
    if(message==WM_NCHITTEST) return HTTRANSPARENT;
    if(message==WM_ERASEBKGND) return 1;
    if(message==WM_PAINT && chrome) { PAINTSTRUCT paint{}; HDC dc=BeginPaint(window,&paint); chrome->paintDocument(dc); EndPaint(window,&paint); return 0; }
    return DefWindowProcW(window,message,wp,lp);
}
UIPreviewChrome::UIPreviewChrome(HWND window,HWND document,UIViewport& view,UIPreviewSettings& options,bool available,std::function<void(bool)> callback,std::function<void()> reload)
    :host(window),viewport(view),settings(options),automaticBodyAvailable(available),changed(std::move(callback)),refresh(std::move(reload))
{
    button=CreateWindowExW(0,L"BUTTON",L"Opções de preview",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,40,40,host,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewButtonId)),GetModuleHandleW(nullptr),nullptr);
    sizeLabel=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_CENTER,0,0,160,22,host,nullptr,GetModuleHandleW(nullptr),nullptr);
    SendMessageW(button,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    SendMessageW(sizeLabel,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    static const bool registered=[] {
        WNDCLASSW cls{}; cls.lpfnWndProc=overlayProc; cls.hInstance=GetModuleHandleW(nullptr); cls.lpszClassName=L"JLScriptPreviewOverlay";
        return RegisterClassW(&cls)!=0 || GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
    }();
    if(registered) overlay=CreateWindowExW(WS_EX_TRANSPARENT|WS_EX_NOACTIVATE,L"JLScriptPreviewOverlay",L"",WS_CHILD,0,0,1,1,document,nullptr,GetModuleHandleW(nullptr),this);
    panel=std::make_unique<UIPreviewPanel>(host,button,viewport,settings,automaticBodyAvailable,[this](UINT command) { apply(command); },static_cast<bool>(refresh));
}
UIPreviewChrome::~UIPreviewChrome() { panel.reset(); if(IsWindow(overlay)) DestroyWindow(overlay); if(IsWindow(button)) DestroyWindow(button); if(IsWindow(sizeLabel)) DestroyWindow(sizeLabel); }
void UIPreviewChrome::setWebFactory(UIPreviewPanel::WebFactory factory) { panel->setWebFactory(std::move(factory)); }
void UIPreviewChrome::place()
{
    RECT rect{}; GetClientRect(host,&rect);
    if (!(GetWindowLongPtrW(host,GWL_STYLE)&WS_CAPTION)) {
        ShowWindow(button,SW_HIDE); ShowWindow(sizeLabel,SW_HIDE);
        if(overlay) ShowWindow(overlay,SW_HIDE);
        if(panel) panel->close(false);
        return;
    }
    SetWindowPos(button,HWND_TOP,std::max(0,static_cast<int>(rect.right)-52),8,40,40,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    const auto buttonRegion=CreateRoundRectRgn(0,0,41,41,14,14);
    if(buttonRegion && !SetWindowRgn(button,buttonRegion,TRUE)) DeleteObject(buttonRegion);
    const auto text=std::to_wstring(viewport.width)+L" × "+std::to_wstring(viewport.height)+L"  "+std::to_wstring(static_cast<int>(std::lround(viewport.scale*100)))+L"%";
    SetWindowTextW(sizeLabel,text.c_str());
    SetWindowPos(sizeLabel,HWND_TOP,std::max(8,viewport.x+(viewport.physicalWidth-190)/2),std::max(8,viewport.y-24),190,20,
                 SWP_NOACTIVATE|(visible && settings.showSize?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
    if(overlay) SetWindowPos(overlay,HWND_TOP,0,0,viewport.physicalWidth,viewport.physicalHeight,
        SWP_NOACTIVATE|(visible && (settings.showSafeArea || settings.showGrid)?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
    if(panel) { if(visible) panel->place(); else panel->close(false); }
}
void UIPreviewChrome::toggle() { visible=!visible; place(); InvalidateRect(host,nullptr,TRUE); changed(false); }
bool UIPreviewChrome::command(WPARAM wp,LPARAM lp)
{
    if(LOWORD(wp)!=previewButtonId || reinterpret_cast<HWND>(lp)!=button) return false;
    if(!visible) { visible=true; place(); }
    panel->toggle(); return true;
}
bool UIPreviewChrome::translate(MSG& message)
{
    if (refresh && message.message==WM_KEYDOWN && message.wParam==VK_F5 && !(message.lParam & (1L<<30))) { refresh(); return true; }
    return panel && panel->translate(message);
}
bool UIPreviewChrome::drawTrigger(const DRAWITEMSTRUCT& draw)
{
    if(draw.hwndItem!=button) return false;
    const auto circle=CreateSolidBrush(draw.itemState&ODS_SELECTED?RGB(92,35,72):RGB(39,32,49));
    const auto outline=CreatePen(PS_SOLID,1,RGB(113,77,137));
    const auto oldBrush=SelectObject(draw.hDC,circle),oldPen=SelectObject(draw.hDC,outline);
    RoundRect(draw.hDC,draw.rcItem.left+1,draw.rcItem.top+1,draw.rcItem.right-1,draw.rcItem.bottom-1,14,14);
    const auto black=CreateSolidBrush(RGB(250,240,255)); SelectObject(draw.hDC,black); SelectObject(draw.hDC,GetStockObject(NULL_PEN));
    const int x=(draw.rcItem.right+draw.rcItem.left)/2,y=(draw.rcItem.bottom+draw.rcItem.top)/2;
    for(const int offset:{-7,0,7}) Ellipse(draw.hDC,x-2,y+offset-2,x+3,y+offset+3);
    SelectObject(draw.hDC,oldPen); SelectObject(draw.hDC,oldBrush); DeleteObject(black); DeleteObject(circle); DeleteObject(outline);
    if(draw.itemState&ODS_FOCUS) { RECT focus=draw.rcItem; InflateRect(&focus,-6,-6); DrawFocusRect(draw.hDC,&focus); }
    return true;
}
void UIPreviewChrome::apply(UINT command)
{
    using namespace UIPreviewActions;
    const auto& presets=UIViewport::presets();
    bool rebuild=false;
    switch(command) {
    case Refresh: if(refresh) refresh(); return;
    case Body: settings.automaticBody=!settings.automaticBody; rebuild=true; break;
    case Background: settings.defaultBackground=!settings.defaultBackground; break;
    case Margin: settings.defaultMargin=!settings.defaultMargin; settings.resetDefaults=false; break;
    case ResetStyles: settings.resetDefaults=!settings.resetDefaults; break;
    case Frame: settings.showFrame=!settings.showFrame; break;
    case Size: settings.showSize=!settings.showSize; break;
    case Safe: settings.showSafeArea=!settings.showSafeArea; break;
    case Grid: settings.showGrid=!settings.showGrid; break;
    case Auto: viewport.automatic=true; viewport.device=UIDevice::Desktop; viewport.orientation=UIOrientation::Auto; break;
    case Portrait: viewport.orient(UIOrientation::Portrait); break;
    case Landscape: viewport.orient(UIOrientation::Landscape); break;
    case Fit: viewport.fit=true; break;
    case Desktop: viewport.select(UIDevice::Desktop,1366,768); viewport.fit=true; break;
    case Tablet: viewport.select(UIDevice::Tablet,768,1024); viewport.fit=true; break;
    case Mobile: viewport.select(UIDevice::Mobile,390,844); viewport.fit=true; break;
    case Reset: viewport.reset(); settings={}; rebuild=true; break;
    case Custom: {
        NumericDialog dialog; dialog.count=2; dialog.min=100; dialog.values[0]=viewport.width; dialog.values[1]=viewport.height;
        if(!numbers(panel->modalOwner(),L"Viewport personalizado",dialog)) return;
        viewport.select(UIDevice::Unspecified,dialog.values[0],dialog.values[1]); viewport.fit=true; break;
    }
    case PaddingCustom: {
        NumericDialog dialog; dialog.max=1000; dialog.values[0]=settings.bodyPadding;
        if(!numbers(panel->modalOwner(),L"Padding do body",dialog)) return;
        settings.bodyPadding=dialog.values[0]; settings.resetDefaults=false; break;
    }
    default:
        if(command>=PresetBase && command<PresetBase+presets.size()) { const auto& preset=presets[command-PresetBase]; viewport.select(preset.device,preset.width,preset.height); viewport.fit=true; }
        else if(command>=ZoomBase && command<=ZoomBase+150) { viewport.fit=false; viewport.zoom=(command-ZoomBase)/100.0; }
        else if(command>=PaddingBase && command<=PaddingBase+24) { settings.bodyPadding=static_cast<int>(command-PaddingBase); settings.resetDefaults=false; }
        break;
    }
    changed(rebuild); place();
}
void UIPreviewChrome::paintHost(HDC dc)
{
    if(!visible || !settings.showFrame) return;
    HPEN pen=CreatePen(PS_SOLID,1,RGB(100,100,100)); const auto oldPen=SelectObject(dc,pen),oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    Rectangle(dc,viewport.x-1,viewport.y-1,viewport.x+viewport.physicalWidth+1,viewport.y+viewport.physicalHeight+1);
    SelectObject(dc,oldBrush); SelectObject(dc,oldPen); DeleteObject(pen);
}
void UIPreviewChrome::paintDocument(HDC dc)
{
    if(!visible) return;
    const int width=viewport.physicalWidth,height=viewport.physicalHeight;
    if(settings.showGrid) {
        HPEN pen=CreatePen(PS_DOT,1,RGB(190,190,190)); const auto old=SelectObject(dc,pen);
        const int step=std::max(4,static_cast<int>(std::lround(16*viewport.scale)));
        for(int x=0;x<width;x+=step) line(dc,x,0,x,height);
        for(int y=0;y<height;y+=step) line(dc,0,y,width,y);
        SelectObject(dc,old); DeleteObject(pen);
    }
    if(settings.showSafeArea) {
        HPEN pen=CreatePen(PS_DASH,1,RGB(20,160,110)); const auto old=SelectObject(dc,pen),brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
        Rectangle(dc,static_cast<int>(settings.safeAreaLeft*viewport.scale),static_cast<int>(settings.safeAreaTop*viewport.scale),
                  width-static_cast<int>(settings.safeAreaRight*viewport.scale),height-static_cast<int>(settings.safeAreaBottom*viewport.scale));
        SelectObject(dc,brush); SelectObject(dc,old); DeleteObject(pen);
    }
}
#endif

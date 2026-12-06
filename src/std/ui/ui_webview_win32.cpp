#include "std/ui/ui_webview_win32.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/concurrency/cancellation.hpp"
#include "runtime/core/object.hpp"
#include "runtime/execution/preview_session.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/json/json_parser.hpp"
#include "std/style/style_object.hpp"
#include "std/style/style_registry.hpp"
#include "std/ui/ui_preview_win32.hpp"
#include "std/ui/ui_preview_brand.hpp"
#include "std/ui/ui_preview_studio_html.hpp"
#include "std/ui/ui_web_document.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <cwchar>
#include <string_view>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <mutex>
#include <openssl/rand.h>
#include <thread>
#include <utility>
#if defined(_WIN32) && defined(JLS_HAVE_WEBVIEW2)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <WebView2.h>
#include <commctrl.h>
#include <objbase.h>
#include <windows.h>

namespace UIWeb {
namespace {
namespace fs = std::filesystem;
constexpr UINT workMessage = WM_APP + 73;
constexpr UINT previewWorkMessage = WM_APP + 74;
constexpr UINT_PTR previewSubclassId = 77;
constexpr std::size_t messageLimit = 64 * 1024, queueLimit = 256;
std::wstring wide(const std::string &text) {
  if (text.empty())
    return {};
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                              static_cast<int>(text.size()), nullptr, 0);
  if (!n)
    throw std::runtime_error("UIWebViewError: UTF-8 invalido.");
  std::wstring out(n, 0);
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                      static_cast<int>(text.size()), out.data(), n);
  return out;
}
std::string narrow(const wchar_t *value) {
  if (!value)
    return {};
  int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, nullptr,
                              0, nullptr, nullptr);
  if (n < 1)
    throw std::runtime_error("UIWebViewError: texto Unicode invalido.");
  std::string out(n, 0);
  WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, out.data(), n,
                      nullptr, nullptr);
  out.pop_back();
  return out;
}
struct TaskText {
  LPWSTR value = nullptr;
  ~TaskText() { CoTaskMemFree(value); }
};
void check(HRESULT result, const char *operation) {
  if (FAILED(result))
    throw std::runtime_error(
        std::string("UIWebViewError: ") + operation + " (HRESULT " +
        std::to_string(static_cast<unsigned long>(result)) + ").");
}
template <class T> struct Com {
  T *value = nullptr;
  Com() = default;
  Com(const Com &) = delete;
  Com &operator=(const Com &) = delete;
  ~Com() { reset(); }
  void reset(T *pointer = nullptr, bool retain = false) {
    if (pointer && retain)
      pointer->AddRef();
    if (value)
      value->Release();
    value = pointer;
  }
  T **out() {
    reset();
    return &value;
  }
  T *operator->() const { return value; }
  explicit operator bool() const { return value != nullptr; }
};
template <class I, class... Args> class Handler final : public I {
  std::atomic<ULONG> references{1};
  GUID id{};
  std::function<HRESULT(Args...)> callback;

public:
  Handler(const wchar_t *uuid, std::function<HRESULT(Args...)> action)
      : callback(std::move(action)) {
    check(IIDFromString(uuid, &id), "handler IID");
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID requested,
                                           void **result) override {
    if (!result)
      return E_POINTER;
    *result = nullptr;
    if (IsEqualIID(requested, IID_IUnknown) || IsEqualIID(requested, id)) {
      *result = static_cast<I *>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
  ULONG STDMETHODCALLTYPE Release() override {
    auto left = --references;
    if (!left)
      delete this;
    return left;
  }
  HRESULT STDMETHODCALLTYPE Invoke(Args... args) override {
    try {
      return callback(args...);
    } catch (...) {
      return E_FAIL;
    }
  }
};
template <class I, class... Args, class F>
I *handler(const wchar_t *uuid, F action) {
  return new Handler<I, Args...>(uuid, std::move(action));
}
std::string randomToken() {
  unsigned char bytes[24];
  if (RAND_bytes(bytes, sizeof(bytes)) != 1)
    throw std::runtime_error("UIWebViewError: aleatoriedade indisponivel.");
  static const char *hex = "0123456789abcdef";
  std::string out;
  for (auto c : bytes) {
    out += hex[c >> 4];
    out += hex[c & 15];
  }
  return out;
}
struct Loader {
  HMODULE module = nullptr;
  using Create = HRESULT(STDAPICALLTYPE *)(
      PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions *,
      ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *);
  using Version = HRESULT(STDAPICALLTYPE *)(PCWSTR, LPWSTR *);
  Create create = nullptr;
  Version version = nullptr;
  std::string reason;
  Loader() {
    std::wstring exe(32768, 0);
    DWORD n =
        GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (!n || n >= exe.size()) {
      reason = "nao foi possivel localizar executavel";
      return;
    }
    exe.resize(n);
    const auto path = fs::path(exe).parent_path() / L"WebView2Loader.dll";
    module = LoadLibraryExW(path.c_str(), nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) {
      reason = "WebView2Loader.dll ausente ao lado do executavel";
      return;
    }
    const auto createSymbol =
        GetProcAddress(module, "CreateCoreWebView2EnvironmentWithOptions");
    const auto versionSymbol =
        GetProcAddress(module, "GetAvailableCoreWebView2BrowserVersionString");
    static_assert(sizeof(create) == sizeof(createSymbol));
    static_assert(sizeof(version) == sizeof(versionSymbol));
    std::memcpy(&create, &createSymbol, sizeof(create));
    std::memcpy(&version, &versionSymbol, sizeof(version));
    if (!create || !version)
      reason = "loader WebView2 incompativel";
  }
  ~Loader() {
    if (module)
      FreeLibrary(module);
  }
};
Loader &loader() {
  static Loader value;
  return value;
}
void serveDocument(ICoreWebView2Environment &environment,
                   ICoreWebView2WebResourceRequestedEventArgs &event,
                   const std::wstring &url, const std::string &html,
                   bool active, bool topLevelOnly = false) {
  Com<ICoreWebView2WebResourceRequest> request;
  check(event.get_Request(request.out()), "resource request");
  TaskText uri, method;
  check(request->get_Uri(&uri.value), "resource URI");
  check(request->get_Method(&method.value), "resource method");
  COREWEBVIEW2_WEB_RESOURCE_CONTEXT context{};
  if (topLevelOnly)
    check(event.get_ResourceContext(&context), "resource context");
  const bool allowed = active && uri.value && url == uri.value &&
      method.value && std::wcscmp(method.value, L"GET") == 0 &&
      (!topLevelOnly || context == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT);
  Com<IStream> stream;
  check(CreateStreamOnHGlobal(nullptr, TRUE, stream.out()), "resource stream");
  if (allowed && !html.empty()) {
    if (html.size() > (std::numeric_limits<ULONG>::max)())
      throw std::runtime_error("UIWebViewError: documento excede o limite de bytes.");
    ULONG written = 0;
    check(stream->Write(html.data(), static_cast<ULONG>(html.size()), &written),
          "resource write");
    if (written != html.size())
      throw std::runtime_error("UIWebViewError: documento incompleto.");
    LARGE_INTEGER zero{};
    check(stream->Seek(zero, STREAM_SEEK_SET, nullptr), "resource seek");
  }
  Com<ICoreWebView2WebResourceResponse> response;
  check(environment.CreateWebResourceResponse(
            stream.value, allowed ? 200 : 403, allowed ? L"OK" : L"Blocked",
            L"Content-Type: text/html; charset=utf-8\r\n"
            L"Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n",
            response.out()),
        "resource response");
  check(event.put_Response(response.value), "resource interception");
}
struct Options {
  std::string title;
  int width = 1000, height = 760;
  bool development = true;
  bool generatedBody = true;
  UIDevice device = UIDevice::Unspecified;
  UIOrientation orientation = UIOrientation::Auto;
  std::optional<int> viewportWidth, viewportHeight;
};
Options options(const UIWindowSpec &spec, bool generatedBody) {
  Options o;
  o.generatedBody = generatedBody;
  o.title = spec.title;
  o.development = spec.development;
  o.device = spec.device;
  o.orientation = spec.orientation;
  o.viewportWidth = spec.viewportWidth;
  o.viewportHeight = spec.viewportHeight;
  const auto pixel = [&](const char *name, int fallback) {
    if (!spec.style)
      return fallback;
    auto it = spec.style->properties().find(name);
    if (it == spec.style->properties().end())
      return fallback;
    const auto &v = it->second;
    if (v.tipo == ValueType::STYLE_LENGTH &&
        v.comprimento.unit == StyleUnit::PX)
      return static_cast<int>(std::clamp(v.comprimento.value, 0.0, 10000.0));
    if (v.tipo == ValueType::NUMBER)
      return static_cast<int>(std::clamp(v.numero, 0.0, 10000.0));
    return fallback;
  };
  o.width = pixel("largura", o.width);
  o.height = pixel("altura", o.height);
  o.width = std::clamp(o.width, 200, 10000);
  o.height = std::clamp(o.height, 150, 10000);
  return o;
}
struct Incoming {
  enum class Kind { Event, Probe, Reload, Validation } kind;
  std::string source, data;
};
struct Command {
  enum class Kind { Update, Script, Reset } kind;
  std::string script;
  Options options;
};
struct StudioWeb {
  enum class Phase { Idle, Environment, Controller, Navigation, Init, Handshake, Ready, Failed };
  Phase phase = Phase::Idle;
  HWND surface = nullptr;
  std::wstring url;
  std::string html;
  std::chrono::steady_clock::time_point deadline;
  std::optional<UINT64> navigation;
  bool initReceived = false, workPosted = false, processingWork = false, focusPending = false;
  bool filter = false, subclass = false;
  std::deque<UINT> actions;
  std::function<void(UINT)> action;
  std::function<std::wstring()> snapshot;
  UIPreviewPanel::WebStatus status;
  Com<ICoreWebView2Controller> controller;
  Com<ICoreWebView2> web;
  EventRegistrationToken starting{}, frame{}, completed{}, resource{}, message{},
      permission{}, popup{}, process{};
};
struct State : std::enable_shared_from_this<State> {
  std::mutex mutex;
  std::condition_variable wake;
  std::deque<Incoming> incoming;
  std::deque<Command> commands;
  std::atomic<HWND> host{nullptr};
  std::atomic<bool> closing{false}, done{false}, ready{false};
  jls::cancellation::Signal callbackCancelled =
      std::make_shared<std::atomic<bool>>(false);
  std::exception_ptr failure;
  std::string html, url;
  fs::path profile, profileBase;
  Options initial, current;
  std::shared_ptr<RendererProbe> probe;
  Com<ICoreWebView2Environment> environment;
  Com<ICoreWebView2Controller> controller;
  Com<ICoreWebView2> web;
  HWND surface = nullptr, workspace = nullptr;
  UIViewport viewport;
  UIPreviewSettings preview;
  std::unique_ptr<UIPreviewChrome> chrome;
  StudioWeb studio;
  EventRegistrationToken navigationToken{}, resourceToken{}, messageToken{},
      permissionToken{}, popupToken{}, completedToken{}, processToken{},
      acceleratorToken{};
  bool registered = false;
  bool fullscreen = false, restoreFullscreen = false, restored = false;
  WINDOWPLACEMENT placement{};
  LONG_PTR windowStyle = WS_OVERLAPPEDWINDOW;
  void fail(std::exception_ptr error) {
    std::lock_guard<std::mutex> lock(mutex);
    if (!failure)
      failure = std::move(error);
    callbackCancelled->store(true);
    closing = true;
    if (host.load())
      PostMessageW(host.load(), WM_CLOSE, 0, 0);
    wake.notify_all();
  }
  void receive(Incoming message) {
    std::lock_guard<std::mutex> lock(mutex);
    if (closing || incoming.size() >= queueLimit)
      return;
    incoming.push_back(std::move(message));
    wake.notify_all();
  }
  void enqueue(Command command) {
    std::lock_guard<std::mutex> lock(mutex);
    if (closing)
      return;
    if (command.kind == Command::Kind::Update && !commands.empty() &&
        commands.back().kind == Command::Kind::Update)
      commands.back() = std::move(command);
    else {
      if (commands.size() >= queueLimit)
        throw std::runtime_error("UIWebViewError: fila de atualizacao cheia.");
      commands.push_back(std::move(command));
    }
    if (host.load())
      PostMessageW(host.load(), workMessage, 0, 0);
  }
};
using StudioPhase = StudioWeb::Phase;

LRESULT CALLBACK previewStudioSubclass(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

void releaseStudio(StudioWeb &studio) {
  if (studio.subclass && IsWindow(studio.surface))
    RemoveWindowSubclass(studio.surface, previewStudioSubclass, previewSubclassId);
  studio.subclass = false;
  if (studio.web) {
    if (studio.starting.value) studio.web->remove_NavigationStarting(studio.starting);
    if (studio.frame.value) studio.web->remove_FrameNavigationStarting(studio.frame);
    if (studio.completed.value) studio.web->remove_NavigationCompleted(studio.completed);
    if (studio.resource.value) studio.web->remove_WebResourceRequested(studio.resource);
    if (studio.filter) studio.web->RemoveWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    if (studio.message.value) studio.web->remove_WebMessageReceived(studio.message);
    if (studio.permission.value) studio.web->remove_PermissionRequested(studio.permission);
    if (studio.popup.value) studio.web->remove_NewWindowRequested(studio.popup);
    if (studio.process.value) studio.web->remove_ProcessFailed(studio.process);
  }
  if (studio.controller) studio.controller->Close();
  studio.web.reset();
  studio.controller.reset();
  studio.surface = nullptr;
  studio.workPosted = false;
  studio.action = {};
  studio.snapshot = {};
  studio.status = {};
  studio.actions.clear();
}

void failStudio(State &state, const std::string &reason) {
  auto &studio = state.studio;
  if (state.closing || studio.phase == StudioPhase::Failed) return;
  studio.phase = StudioPhase::Failed;
  if (studio.controller) studio.controller->put_IsVisible(FALSE);
  if (studio.status) studio.status(false, reason);
  // WebView2 forbids closing its controller from inside its event handlers.
  if (const HWND host = state.host.load())
    PostMessageW(host, previewWorkMessage, 0, 0);
}

template <class Interface, class... Args, class Action>
Interface *studioHandler(const std::shared_ptr<State> &state, const wchar_t *uuid,
                         Action action) {
  return handler<Interface, Args...>(
      uuid, [weak = std::weak_ptr<State>(state), action = std::move(action)]
      (Args... args) -> HRESULT {
        const auto current = weak.lock();
        if (!current || current->closing || current->studio.phase == StudioPhase::Failed)
          return S_OK;
        try {
          return action(*current, args...);
        } catch (const std::exception &error) {
          failStudio(*current, error.what());
        } catch (...) {
          failStudio(*current, "excecao desconhecida em evento WebView2");
        }
        return S_OK;
      });
}

void updateStudioSurface(StudioWeb &studio, bool notifyPosition = false) {
  if (!studio.controller || !studio.surface) return;
  RECT bounds{}, previous{};
  if (!GetClientRect(studio.surface, &bounds))
    throw std::runtime_error("Preview Studio: GetClientRect falhou (Win32 " + std::to_string(GetLastError()) + ").");
  check(studio.controller->get_Bounds(&previous), "preview get_Bounds");
  const bool hasArea = bounds.right > bounds.left && bounds.bottom > bounds.top;
  if (hasArea && !EqualRect(&bounds, &previous))
    check(studio.controller->put_Bounds(bounds), "preview put_Bounds");
  const BOOL visible = studio.phase == StudioPhase::Ready && IsWindowVisible(studio.surface) && hasArea;
  BOOL wasVisible = FALSE;
  check(studio.controller->get_IsVisible(&wasVisible), "preview get_IsVisible");
  if (!!wasVisible != !!visible)
    check(studio.controller->put_IsVisible(visible), "preview put_IsVisible");
  if (notifyPosition)
    check(studio.controller->NotifyParentWindowPositionChanged(), "preview parent position");
}

void queueStudioState(State &state) {
  auto &studio = state.studio;
  if (state.closing || studio.phase != StudioPhase::Ready || studio.workPosted ||
      studio.processingWork) return;
  if (const HWND host = state.host.load()) {
    if (PostMessageW(host, previewWorkMessage, 0, 0)) studio.workPosted = true;
    else failStudio(state, "nao foi possivel agendar o estado (Win32 " + std::to_string(GetLastError()) + ")");
  }
}

LRESULT CALLBACK previewStudioSubclass(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                        UINT_PTR id, DWORD_PTR data) {
  auto &state = *reinterpret_cast<State *>(data);
  auto &studio = state.studio;
  if (message == WM_NCDESTROY) {
    RemoveWindowSubclass(window, previewStudioSubclass, id);
    studio.subclass = false;
    studio.surface = nullptr;
  }
  const LRESULT result = DefSubclassProc(window, message, wp, lp);
  if (state.closing || studio.phase == StudioPhase::Failed) return result;
  try {
    if (message == WM_SIZE || message == WM_SHOWWINDOW || message == WM_WINDOWPOSCHANGED)
      updateStudioSurface(studio, message == WM_WINDOWPOSCHANGED);
    if (message == WM_SHOWWINDOW && wp)
      queueStudioState(state);
  } catch (const std::exception &error) {
    failStudio(state, error.what());
  }
  return result;
}

void postStudioState(StudioWeb &studio) {
  check(studio.web->PostWebMessageAsJson(studio.snapshot().c_str()),
        "preview PostWebMessageAsJson");
}

void processStudioWork(State &state) {
  auto &studio = state.studio;
  studio.workPosted = false;
  if (state.closing || studio.processingWork) return;
  if (studio.phase == StudioPhase::Failed) {
    releaseStudio(studio);
    return;
  }
  if (studio.phase != StudioPhase::Ready) return;
  studio.processingWork = true;
  try {
    if (std::exchange(studio.focusPending, false) && IsWindowVisible(studio.surface))
      check(studio.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC),
            "preview MoveFocus");
    // Run native actions after COM has returned. A custom resolution or padding
    // action opens a Win32 modal loop, so it must not run inside WebMessageReceived.
    auto actions = std::exchange(studio.actions, {});
    for (const UINT action : actions) {
      if (state.closing || studio.phase != StudioPhase::Ready ||
          !IsWindowVisible(studio.surface)) break;
      studio.action(action);
    }
    if (!state.closing && studio.phase == StudioPhase::Ready && IsWindowVisible(studio.surface))
      postStudioState(studio);
  } catch (const std::exception &error) {
    failStudio(state, error.what());
  } catch (...) {
    failStudio(state, "excecao desconhecida ao aplicar acao do painel");
  }
  studio.processingWork = false;
  if (studio.phase == StudioPhase::Failed) releaseStudio(studio);
  else if (!studio.actions.empty()) queueStudioState(state);
}

bool allowedStudioAction(UINT id) {
  using namespace UIPreviewActions;
  return (id >= Body && id <= Refresh) || (id >= Desktop && id <= Mobile) ||
         id == Close || (id >= ZoomBase + 25 && id <= ZoomBase + 150 && id % 5 == 0) ||
         (id >= PresetBase && id < PresetBase + UIViewport::presets().size()) ||
         id == PaddingBase || id == PaddingBase + 8 ||
         id == PaddingBase + 16 || id == PaddingBase + 24;
}

void sendInitialStudioState(StudioWeb &studio) {
  // Chromium can deliver the document's init before or after NavigationCompleted.
  if (studio.phase == StudioPhase::Init && studio.initReceived) {
    studio.phase = StudioPhase::Handshake;
    postStudioState(studio);
  }
}

void installStudio(const std::shared_ptr<State> &state) {
  auto &studio = state->studio;
  Com<ICoreWebView2Settings> settings;
  check(studio.web->get_Settings(settings.out()), "preview settings");
  check(settings->put_IsScriptEnabled(TRUE), "preview scripts");
  check(settings->put_IsWebMessageEnabled(TRUE), "preview messages");
  check(settings->put_AreHostObjectsAllowed(FALSE), "preview host objects");
  check(settings->put_AreDefaultScriptDialogsEnabled(FALSE), "preview dialogs");
  check(settings->put_AreDevToolsEnabled(FALSE), "preview devtools");
  check(settings->put_AreDefaultContextMenusEnabled(FALSE), "preview menus");
  check(settings->put_IsStatusBarEnabled(FALSE), "preview status bar");

  const auto subscribe = [&](auto *callback, auto add, EventRegistrationToken &token,
                             const char *operation) {
    const auto hr = (studio.web.value->*add)(callback, &token);
    callback->Release();
    check(hr, operation);
  };
  subscribe(studioHandler<ICoreWebView2NavigationStartingEventHandler,
                          ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *>(
      state, L"{9adbe429-f36d-432b-9ddc-f8881fbd76e3}",
      [](State &current, ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *event) {
        auto &panel = current.studio;
        TaskText uri;
        check(event->get_Uri(&uri.value), "preview navigation URI");
        BOOL redirected = FALSE;
        check(event->get_IsRedirected(&redirected), "preview navigation redirect");
        const bool allowed = panel.phase == StudioPhase::Navigation && !panel.navigation &&
            !redirected && uri.value && panel.url == uri.value;
        check(event->put_Cancel(!allowed), "preview navigation policy");
        if (allowed) {
          UINT64 id = 0;
          check(event->get_NavigationId(&id), "preview navigation id");
          panel.navigation = id;
        }
        return S_OK;
      }), &ICoreWebView2::add_NavigationStarting, studio.starting, "preview navigation handler");
  subscribe(handler<ICoreWebView2NavigationStartingEventHandler,
                    ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *>(
      L"{9adbe429-f36d-432b-9ddc-f8881fbd76e3}",
      [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *event) {
        return event->put_Cancel(TRUE);
      }), &ICoreWebView2::add_FrameNavigationStarting, studio.frame, "preview frame policy");

  subscribe(studioHandler<ICoreWebView2WebResourceRequestedEventHandler,
                          ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *>(
      state, L"{ab00b74c-15f1-4646-80e8-e76341d25d71}",
      [](State &current, ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *event) {
        const auto &panel = current.studio;
        serveDocument(*current.environment.value, *event, panel.url, panel.html,
                      panel.phase == StudioPhase::Navigation && panel.navigation.has_value(), true);
        return S_OK;
      }), &ICoreWebView2::add_WebResourceRequested, studio.resource, "preview resource handler");
  check(studio.web->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL),
        "preview resource filter");
  studio.filter = true;

  subscribe(studioHandler<ICoreWebView2NavigationCompletedEventHandler,
                          ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *>(
      state, L"{d33a35bf-1c49-4f98-93ab-006e0533fe1c}",
      [](State &current, ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *event) {
        auto &panel = current.studio;
        UINT64 id = 0;
        check(event->get_NavigationId(&id), "preview completed navigation id");
        if (panel.phase != StudioPhase::Navigation || panel.navigation != id) return S_OK;
        BOOL ok = FALSE;
        check(event->get_IsSuccess(&ok), "preview navigation result");
        if (!ok) {
          COREWEBVIEW2_WEB_ERROR_STATUS code{};
          check(event->get_WebErrorStatus(&code), "preview navigation error status");
          throw std::runtime_error("navegacao do documento interno falhou (WebErrorStatus " +
                                   std::to_string(static_cast<int>(code)) + ")");
        }
        panel.phase = StudioPhase::Init;
        sendInitialStudioState(panel);
        return S_OK;
      }), &ICoreWebView2::add_NavigationCompleted, studio.completed, "preview completion handler");
  subscribe(handler<ICoreWebView2PermissionRequestedEventHandler,
                    ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *>(
      L"{15e1c6a3-c72a-4df3-91d7-d097fbec6bfd}",
      [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *event) {
        return event->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
      }), &ICoreWebView2::add_PermissionRequested, studio.permission, "preview permission policy");
  subscribe(handler<ICoreWebView2NewWindowRequestedEventHandler,
                    ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *>(
      L"{d4c185fe-c81c-4989-97af-2d3fa7ab5651}",
      [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *event) {
        return event->put_Handled(TRUE);
      }), &ICoreWebView2::add_NewWindowRequested, studio.popup, "preview popup policy");
  subscribe(studioHandler<ICoreWebView2ProcessFailedEventHandler,
                          ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *>(
      state, L"{79e0aea4-990b-42d9-aa1d-0fcc2e5bc7f1}",
      [](State &current, ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *event) {
        COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
        check(event->get_ProcessFailedKind(&kind), "preview process failure kind");
        failStudio(current, "processo do painel falhou (tipo " + std::to_string(static_cast<int>(kind)) + ")");
        return S_OK;
      }), &ICoreWebView2::add_ProcessFailed, studio.process, "preview process handler");
  subscribe(studioHandler<ICoreWebView2WebMessageReceivedEventHandler,
                          ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *>(
      state, L"{57213f19-00e6-49fa-8e07-898ea01ecbd2}",
      [](State &current, ICoreWebView2 *sender, ICoreWebView2WebMessageReceivedEventArgs *event) {
        auto &panel = current.studio;
        if (sender != panel.web.value || !panel.navigation) return S_OK;
        TaskText source, value;
        check(event->get_Source(&source.value), "preview message source");
        if (!source.value || panel.url != source.value ||
            FAILED(event->TryGetWebMessageAsString(&value.value)) || !value.value) return S_OK;
        const std::wstring_view message(value.value);
        if (message == L"init") {
          panel.initReceived = true;
          sendInitialStudioState(panel);
        } else if (message == L"ready" && panel.phase == StudioPhase::Handshake) {
          panel.phase = StudioPhase::Ready;
          if (!panel.status(true, {})) {
            failStudio(current, "janela do painel indisponivel no handshake");
            return S_OK;
          }
          updateStudioSurface(panel);
          panel.focusPending = true;
          queueStudioState(current);
        } else if (message == L"script-error") {
          failStudio(current, "JavaScript do painel falhou ao construir ou atualizar os controles");
        } else if (panel.phase == StudioPhase::Ready && IsWindowVisible(panel.surface) &&
                   !message.empty() && message.size() <= 4 &&
                   message.find_first_not_of(L"0123456789") == std::wstring_view::npos) {
          UINT id = 0;
          for (const auto digit : message) id = id * 10 + static_cast<UINT>(digit - L'0');
          if (allowedStudioAction(id) && panel.actions.size() < 32) {
            panel.actions.push_back(id);
            queueStudioState(current);
          }
        }
        return S_OK;
      }), &ICoreWebView2::add_WebMessageReceived, studio.message, "preview message handler");

  if (!SetWindowSubclass(studio.surface, previewStudioSubclass, previewSubclassId,
                         reinterpret_cast<DWORD_PTR>(state.get())))
    throw std::runtime_error("Preview Studio: SetWindowSubclass falhou (Win32 " +
                             std::to_string(GetLastError()) + ").");
  studio.subclass = true;
  studio.phase = StudioPhase::Navigation;
  updateStudioSurface(studio);
  check(studio.web->Navigate(studio.url.c_str()), "preview internal Navigate");
}

void startStudioController(const std::shared_ptr<State> &state) {
  auto &studio = state->studio;
  if (studio.phase != StudioPhase::Environment || !state->environment) return;
  studio.phase = StudioPhase::Controller;
  auto *ready = handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                        HRESULT, ICoreWebView2Controller *>(
      L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}",
      [weak = std::weak_ptr<State>(state)](HRESULT result, ICoreWebView2Controller *controller) {
        const auto current = weak.lock();
        if (!current || current->closing || current->studio.phase != StudioPhase::Controller ||
            !IsWindow(current->studio.surface)) {
          if (controller) controller->Close();
          return S_OK;
        }
        try {
          check(result, "preview CreateCoreWebView2Controller callback");
          if (!controller) throw std::runtime_error("WebView2 retornou controller nulo para o painel");
          current->studio.controller.reset(controller, true);
          check(controller->put_IsVisible(FALSE), "preview initial visibility");
          check(controller->get_CoreWebView2(current->studio.web.out()), "preview get_CoreWebView2");
          if (!current->studio.web) throw std::runtime_error("WebView2 retornou instancia nula para o painel");
          installStudio(current);
        } catch (const std::exception &error) {
          failStudio(*current, error.what());
        } catch (...) {
          failStudio(*current, "excecao desconhecida na criacao do controller");
        }
        return S_OK;
      });
  const HRESULT result = state->environment->CreateCoreWebView2Controller(studio.surface, ready);
  ready->Release();
  check(result, "preview CreateCoreWebView2Controller request");
}

void openStudio(const std::shared_ptr<State> &state, HWND surface,
                std::function<void(UINT)> action, std::function<std::wstring()> snapshot,
                UIPreviewPanel::WebStatus status) {
  auto &studio = state->studio;
  studio.status = std::move(status);
  studio.phase = StudioPhase::Environment;
  try {
    studio.surface = surface;
    studio.action = std::move(action);
    studio.snapshot = std::move(snapshot);
    studio.url = wide("https://preview-" + randomToken() + ".jls.invalid/studio.html");
    studio.html = narrow(previewStudioHtml);
    studio.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    startStudioController(state);
  } catch (const std::exception &error) {
    failStudio(*state, error.what());
  } catch (...) {
    failStudio(*state, "excecao desconhecida ao preparar o painel");
  }
}

void checkStudioDeadline(State &state) {
  const auto phase = state.studio.phase;
  if (phase == StudioPhase::Idle || phase == StudioPhase::Ready ||
      phase == StudioPhase::Failed || std::chrono::steady_clock::now() < state.studio.deadline)
    return;
  const char *step = phase == StudioPhase::Environment ? "ambiente WebView2" :
      phase == StudioPhase::Controller ? "CreateCoreWebView2Controller" :
      phase == StudioPhase::Navigation ? "NavigationCompleted" :
      phase == StudioPhase::Init ? "mensagem init" : "mensagem ready apos envio do estado";
  failStudio(state, std::string("timeout aguardando ") + step);
}

// Every COM callback reports failure through its originating window. Returning
// E_FAIL alone can leave a loaded window permanently waiting for readiness.
template <class I, class... Args, class F>
I *stateHandler(const std::shared_ptr<State> &state, const wchar_t *uuid,
                F action) {
  std::weak_ptr<State> weak = state;
  return handler<I, Args...>(
      uuid, [weak, action = std::move(action)](Args... values) -> HRESULT {
        try {
          return action(values...);
        } catch (...) {
          if (auto current = weak.lock())
            current->fail(std::current_exception());
          return E_FAIL;
        }
      });
}
void execute(const std::shared_ptr<State> &state, const std::string &script,
             bool probe = false, bool validate = false) {
  if (!state->web || state->closing)
    return;
  const auto weak = std::weak_ptr<State>(state);
  auto *callback = stateHandler<ICoreWebView2ExecuteScriptCompletedHandler,
                                HRESULT, LPCWSTR>(
      state, L"{49511172-cc67-4bca-9923-137112f4c4cc}",
      [weak, probe, validate](HRESULT error, LPCWSTR result) {
        if (auto s = weak.lock()) {
          if (s->closing)
            return S_OK;
          if (FAILED(error)) {
            s->fail(std::make_exception_ptr(
                std::runtime_error("UIWebViewError: falha ao atualizar DOM.")));
            return S_OK;
          }
          if (probe)
            s->receive({Incoming::Kind::Probe, {}, narrow(result)});
          else if (validate)
            s->receive({Incoming::Kind::Validation, {}, narrow(result)});
        }
        return S_OK;
      });
  const HRESULT error =
      state->web->ExecuteScript(wide(script).c_str(), callback);
  callback->Release();
  check(error, "ExecuteScript");
}
void configure(const std::shared_ptr<State> &state, bool metrics) {
  HWND host = state->host.load();
  if (!host)
    return;
  RECT rect{};
  GetClientRect(host, &rect);
  if (metrics) {
    const auto &o = state->current;
    if (o.device != UIDevice::Unspecified || o.viewportWidth ||
        o.viewportHeight) {
      const auto preset = UIDevices::preset(o.device);
      state->viewport.select(o.device, o.viewportWidth.value_or(preset.width),
                             o.viewportHeight.value_or(preset.height));
      if (o.orientation != UIOrientation::Auto)
        state->viewport.orient(o.orientation);
      state->viewport.fit = o.development;
    } else
      state->viewport.automatic = true;
  }
  const int toolbar = state->workspace && !state->fullscreen ? 56 : 0;
  if (state->workspace)
    MoveWindow(state->workspace, 0, toolbar, std::max(1L, rect.right), std::max(1L, rect.bottom - toolbar), TRUE);
  state->viewport.resizeHost(rect.right, std::max(1L, rect.bottom - toolbar));
  const auto &v = state->viewport;
  MoveWindow(state->surface, v.x, v.y, v.physicalWidth, v.physicalHeight, TRUE);
  if (state->controller) {
    RECT bounds{0, 0, v.physicalWidth, v.physicalHeight};
    check(state->controller->put_Bounds(bounds), "viewport bounds");
    check(state->controller->put_ZoomFactor(std::clamp(v.scale, 0.25, 5.0)),
          "viewport zoom");
  }
  if (state->web && state->ready)
    execute(state, previewScript(state->preview));
  if (state->chrome)
    state->chrome->place();
  queueStudioState(*state);
  InvalidateRect(host, nullptr, TRUE);
}
void processCommands(const std::shared_ptr<State> &state) {
  if (!state->ready) {
    // Host metrics may change while Chromium initializes, but DOM updates must
    // remain queued until the internal document has finished navigating.
    std::optional<Options> latest;
    {
      std::lock_guard<std::mutex> lock(state->mutex);
      for (const auto &command : state->commands)
        if (command.kind == Command::Kind::Update)
          latest = command.options;
    }
    if (latest) {
      state->current = *latest;
      SetWindowTextW(state->host.load(), wide(state->current.title).c_str());
      configure(state, true);
    }
    return;
  }
  std::deque<Command> commands;
  {
    std::lock_guard<std::mutex> lock(state->mutex);
    commands.swap(state->commands);
  }
  for (auto &command : commands) {
    if (state->closing)
      return;
    if (command.kind == Command::Kind::Update) {
      state->current = command.options;
      SetWindowTextW(state->host.load(), wide(state->current.title).c_str());
      configure(state, true);
      execute(state, command.script, false, true);
    } else if (command.kind == Command::Kind::Reset) {
      state->viewport.reset();
      state->preview = {};
      configure(state, true);
    } else
      execute(state, command.script, true);
  }
}
void toggleFullscreen(const std::shared_ptr<State> &state) {
  const auto window = state->host.load();
  if (!window || state->closing)
    return;
  if (!state->fullscreen) {
    state->placement.length = sizeof(WINDOWPLACEMENT);
    if (!GetWindowPlacement(window, &state->placement))
      throw std::runtime_error(
          "UIWebViewError: nao foi possivel guardar a janela.");
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST),
                         &monitor))
      throw std::runtime_error("UIWebViewError: monitor indisponivel.");
    state->windowStyle = GetWindowLongPtrW(window, GWL_STYLE);
    SetWindowLongPtrW(window, GWL_STYLE,
                      state->windowStyle &
                          ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW));
    if (!SetWindowPos(window, nullptr, monitor.rcMonitor.left,
                      monitor.rcMonitor.top,
                      monitor.rcMonitor.right - monitor.rcMonitor.left,
                      monitor.rcMonitor.bottom - monitor.rcMonitor.top,
                      SWP_NOOWNERZORDER | SWP_NOZORDER | SWP_FRAMECHANGED |
                          SWP_NOACTIVATE))
      throw std::runtime_error("UIWebViewError: fullscreen falhou.");
    state->fullscreen = true;
  } else {
    SetWindowLongPtrW(window, GWL_STYLE, state->windowStyle);
    if (!SetWindowPlacement(window, &state->placement) ||
        !SetWindowPos(window, nullptr, 0, 0, 0, 0,
                      SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER |
                          SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE))
      throw std::runtime_error("UIWebViewError: restaurar fullscreen falhou.");
    state->fullscreen = false;
  }
  configure(state, false);
}
LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
  auto *state =
      reinterpret_cast<State *>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (message == WM_NCCREATE) {
    state = static_cast<State *>(
        reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    return DefWindowProcW(window, message, wp, lp);
  }
  if (state) {
    try {
      if (message == WM_SETFOCUS && state->controller) {
        check(state->controller->MoveFocus(
                  COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC),
              "focus webview");
        return 0;
      }
      if (message == WM_CLOSE) {
        // A user closing the native window also cancels a running JLScript
        // callback cooperatively. Owner-requested app.close() may finish its
        // callback normally; no thread is detached or forcibly terminated.
        if (!state->closing)
          state->callbackCancelled->store(true);
        state->closing = true;
        DestroyWindow(window);
        return 0;
      }
      if (message == WM_SIZE && state->surface) {
        configure(state->shared_from_this(), false);
        return 0;
      }
      if (message == WM_COMMAND && state->chrome &&
          state->chrome->command(wp, lp))
        return 0;
      if (message == WM_DRAWITEM && state->chrome &&
          state->chrome->drawTrigger(*reinterpret_cast<DRAWITEMSTRUCT *>(lp)))
        return TRUE;
      if (message == WM_MOVE && state->chrome)
        state->chrome->place();
      if (message == previewWorkMessage) {
        processStudioWork(*state);
        return 0;
      }
      if (message == workMessage) {
        processCommands(state->shared_from_this());
        return 0;
      }
      if (message == WM_ERASEBKGND) {
        RECT r{};
        GetClientRect(window, &r);
        HBRUSH brush = CreateSolidBrush(RGB(19, 17, 25));
        FillRect(reinterpret_cast<HDC>(wp), &r, brush);
        DeleteObject(brush);
        return 1;
      }
      if (message == WM_PAINT && state->workspace) {
        PAINTSTRUCT ps{}; HDC dc=BeginPaint(window,&ps);
        if (!state->fullscreen) {
          RECT r{}; GetClientRect(window,&r); r.bottom=56;
          HBRUSH bg=CreateSolidBrush(RGB(23,20,30)); FillRect(dc,&r,bg); DeleteObject(bg);
          if(auto icon=UIPreviewBrand::icon()) DrawIconEx(dc,14,12,icon,32,32,0,nullptr,DI_NORMAL);
          SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(245,242,250));
          auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
          RECT title{56,0,std::max(56L,r.right-68),56};
          DrawTextW(dc,L"JLScript Preview",-1,&title,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
          SelectObject(dc,old);
          HPEN pen=CreatePen(PS_SOLID,1,RGB(64,52,80)); auto oldPen=SelectObject(dc,pen);
          MoveToEx(dc,0,55,nullptr); LineTo(dc,r.right,55); SelectObject(dc,oldPen); DeleteObject(pen);
        }
        EndPaint(window,&ps); return 0;
      }
      if (message == WM_DESTROY)
        return 0;
    } catch (...) {
      state->fail(std::current_exception());
      return 0;
    }
  }
  return DefWindowProcW(window, message, wp, lp);
}
void readyProbe(const std::shared_ptr<State> &state) {
  if (!state->probe || state->probe->script.empty())
    return;
  if (state->probe->screenshotPath.empty()) {
    execute(state, state->probe->script, true);
    return;
  }
  auto stream = std::make_shared<Com<IStream>>();
  check(CreateStreamOnHGlobal(nullptr, TRUE, stream->out()),
        "screenshot stream");
  std::weak_ptr<State> weak = state;
  auto *callback =
      stateHandler<ICoreWebView2CapturePreviewCompletedHandler, HRESULT>(
          state, L"{697e05e9-3d8f-45fa-96f4-8ffe1ededaf5}",
          [weak, stream](HRESULT error) {
            if (auto s = weak.lock()) {
              try {
                check(error, "CapturePreview");
                STATSTG info{};
                check(stream->value->Stat(&info, STATFLAG_NONAME),
                      "screenshot stat");
                if (info.cbSize.QuadPart > 64 * 1024 * 1024)
                  throw std::runtime_error(
                      "UIWebViewError: screenshot excessivo.");
                LARGE_INTEGER zero{};
                check(stream->value->Seek(zero, STREAM_SEEK_SET, nullptr),
                      "screenshot seek");
                std::vector<char> bytes(
                    static_cast<std::size_t>(info.cbSize.QuadPart));
                ULONG count = 0;
                check(stream->value->Read(bytes.data(),
                                          static_cast<ULONG>(bytes.size()),
                                          &count),
                      "screenshot read");
                if (count != bytes.size())
                  throw std::runtime_error(
                      "UIWebViewError: screenshot incompleto.");
                std::ofstream file(fs::u8path(s->probe->screenshotPath),
                                   std::ios::binary | std::ios::trunc);
                file.write(bytes.data(),
                           static_cast<std::streamsize>(bytes.size()));
                file.close();
                if (!file)
                  throw std::runtime_error(
                      "UIWebViewError: screenshot nao gravado.");
                execute(s, s->probe->script, true);
              } catch (...) {
                s->fail(std::current_exception());
              }
            }
            return S_OK;
          });
  HRESULT error = state->web->CapturePreview(
      COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream->value, callback);
  callback->Release();
  check(error, "CapturePreview start");
}
void install(const std::shared_ptr<State> &state) {
  std::weak_ptr<State> weak = state;
  Com<ICoreWebView2Settings> settings;
  check(state->web->get_Settings(settings.out()), "settings");
  check(settings->put_IsScriptEnabled(TRUE), "script");
  check(settings->put_IsWebMessageEnabled(TRUE), "web message");
  check(settings->put_AreDefaultScriptDialogsEnabled(FALSE), "dialogs");
  check(settings->put_AreDevToolsEnabled(FALSE), "devtools");
  check(settings->put_AreDefaultContextMenusEnabled(FALSE), "menus");
  check(settings->put_AreHostObjectsAllowed(FALSE), "host objects");
  check(settings->put_IsStatusBarEnabled(FALSE), "statusbar");
  auto *accelerator =
      stateHandler<ICoreWebView2AcceleratorKeyPressedEventHandler,
                   ICoreWebView2Controller *,
                   ICoreWebView2AcceleratorKeyPressedEventArgs *>(
          state, L"{b29c7e28-fa79-41a8-8e44-65811c76dcb2}",
          [weak](ICoreWebView2Controller *,
                 ICoreWebView2AcceleratorKeyPressedEventArgs *event) {
            auto current = weak.lock();
            if (!current || current->closing)
              return S_OK;
            UINT key = 0;
            COREWEBVIEW2_KEY_EVENT_KIND kind{};
            INT flags = 0;
            check(event->get_VirtualKey(&key), "accelerator key");
            check(event->get_KeyEventKind(&kind), "accelerator kind");
            check(event->get_KeyEventLParam(&flags), "accelerator flags");
            if (key == VK_F11 &&
                (kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN ||
                 kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)) {
              check(event->put_Handled(TRUE), "fullscreen accelerator");
              if (!(static_cast<unsigned>(flags) & (1U << 30)))
                toggleFullscreen(current);
            }
            return S_OK;
          });
  check(state->controller->add_AcceleratorKeyPressed(accelerator,
                                                     &state->acceleratorToken),
        "accelerator handler");
  accelerator->Release();
  auto *nav =
      stateHandler<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2 *,
                   ICoreWebView2NavigationStartingEventArgs *>(
          state, L"{9adbe429-f36d-432b-9ddc-f8881fbd76e3}",
          [weak](ICoreWebView2 *,
                 ICoreWebView2NavigationStartingEventArgs *event) {
            auto s = weak.lock();
            TaskText uri;
            check(event->get_Uri(&uri.value), "navigation URI");
            const bool internal =
                s && !s->closing && narrow(uri.value) == s->url;
            check(event->put_Cancel(!internal || s->ready),
                  "navigation policy");
            if (internal && s->ready)
              s->receive({Incoming::Kind::Reload, {}, {}});
            return S_OK;
          });
  check(state->web->add_NavigationStarting(nav, &state->navigationToken),
        "navigation handler");
  nav->Release();
  auto *resources = stateHandler<ICoreWebView2WebResourceRequestedEventHandler,
                                 ICoreWebView2 *,
                                 ICoreWebView2WebResourceRequestedEventArgs *>(
      state, L"{ab00b74c-15f1-4646-80e8-e76341d25d71}",
      [weak](ICoreWebView2 *,
             ICoreWebView2WebResourceRequestedEventArgs *event) {
        auto s = weak.lock();
        if (!s)
          return S_OK;
        serveDocument(*s->environment.value, *event, wide(s->url), s->html, !s->closing);
        return S_OK;
      });
  check(state->web->AddWebResourceRequestedFilter(
            L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL),
        "resource filter");
  check(state->web->add_WebResourceRequested(resources, &state->resourceToken),
        "resource handler");
  resources->Release();
  auto *messages =
      stateHandler<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2 *,
                   ICoreWebView2WebMessageReceivedEventArgs *>(
          state, L"{57213f19-00e6-49fa-8e07-898ea01ecbd2}",
          [weak](ICoreWebView2 *,
                 ICoreWebView2WebMessageReceivedEventArgs *event) {
            auto s = weak.lock();
            if (!s || s->closing)
              return S_OK;
            TaskText uri, json;
            check(event->get_Source(&uri.value), "message source");
            const auto source = narrow(uri.value);
            if (source != s->url)
              return S_OK;
            check(event->get_WebMessageAsJson(&json.value), "message JSON");
            if (json.value && wcslen(json.value) > messageLimit)
              return S_OK;
            auto data = narrow(json.value);
            if (data.size() <= messageLimit)
              s->receive({Incoming::Kind::Event, source, std::move(data)});
            return S_OK;
          });
  check(state->web->add_WebMessageReceived(messages, &state->messageToken),
        "message handler");
  messages->Release();
  auto *permissions = stateHandler<ICoreWebView2PermissionRequestedEventHandler,
                                   ICoreWebView2 *,
                                   ICoreWebView2PermissionRequestedEventArgs *>(
      state, L"{15e1c6a3-c72a-4df3-91d7-d097fbec6bfd}",
      [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *event) {
        return event->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
      });
  check(
      state->web->add_PermissionRequested(permissions, &state->permissionToken),
      "permission handler");
  permissions->Release();
  auto *popup =
      stateHandler<ICoreWebView2NewWindowRequestedEventHandler, ICoreWebView2 *,
                   ICoreWebView2NewWindowRequestedEventArgs *>(
          state, L"{d4c185fe-c81c-4989-97af-2d3fa7ab5651}",
          [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *event) {
            return event->put_Handled(TRUE);
          });
  check(state->web->add_NewWindowRequested(popup, &state->popupToken),
        "popup handler");
  popup->Release();
  auto *failed = stateHandler<ICoreWebView2ProcessFailedEventHandler,
                              ICoreWebView2 *,
                              ICoreWebView2ProcessFailedEventArgs *>(
      state, L"{79e0aea4-990b-42d9-aa1d-0fcc2e5bc7f1}",
      [weak](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *event) {
        if (auto current = weak.lock()) {
          COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
          check(event->get_ProcessFailedKind(&kind), "process failure kind");
          current->fail(std::make_exception_ptr(std::runtime_error(
              "UIWebViewProcessError: processo de apresentacao falhou (tipo " +
              std::to_string(static_cast<int>(kind)) + ").")));
        }
        return S_OK;
      });
  check(state->web->add_ProcessFailed(failed, &state->processToken),
        "process failure handler");
  failed->Release();
  auto *completed = stateHandler<ICoreWebView2NavigationCompletedEventHandler,
                                 ICoreWebView2 *,
                                 ICoreWebView2NavigationCompletedEventArgs *>(
      state, L"{d33a35bf-1c49-4f98-93ab-006e0533fe1c}",
      [weak](ICoreWebView2 *,
             ICoreWebView2NavigationCompletedEventArgs *event) {
        if (auto s = weak.lock()) {
          if (s->closing)
            return S_OK;
          BOOL success = FALSE;
          check(event->get_IsSuccess(&success), "navigation result");
          if (!success) {
            s->fail(std::make_exception_ptr(std::runtime_error(
                "UIWebViewError: documento interno nao carregou.")));
            return S_OK;
          }
          s->ready = true;
          execute(s,
                  "window.__jlsReport || ({ok:false,error:'Documento interno "
                  "nao inicializado'})",
                  false, true);
          configure(s, false);
          // The host received WM_SETFOCUS before the asynchronous controller
          // existed. Hand keyboard focus to the ready document as well.
          check(s->controller->MoveFocus(
                    COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC),
                "initial webview focus");
          processCommands(s);
          readyProbe(s);
          s->wake.notify_all();
        }
        return S_OK;
      });
  check(state->web->add_NavigationCompleted(completed, &state->completedToken),
        "navigation completed handler");
  completed->Release();
  state->registered = true;
  check(state->web->Navigate(wide(state->url).c_str()), "internal navigation");
}
void cleanProfile(const std::shared_ptr<State> &state) {
  if (state->profile.empty())
    return;
  // Only this freshly-created child is eligible, never an arbitrary computed
  // path.
  const auto base = fs::absolute(state->profileBase).lexically_normal();
  const auto path = fs::absolute(state->profile).lexically_normal();
  if (path.parent_path() != base ||
      path.filename().wstring().find(L"session-") != 0)
    return;
  const auto baseAttributes = GetFileAttributesW(base.c_str());
  const auto profileAttributes = GetFileAttributesW(path.c_str());
  if (baseAttributes == INVALID_FILE_ATTRIBUTES ||
      (baseAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
      (profileAttributes != INVALID_FILE_ATTRIBUTES &&
       (profileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)))
    return;
  std::error_code error;
  for (int attempt = 0; attempt < 10; ++attempt) {
    fs::remove_all(path, error);
    if (!error)
      return;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  std::cerr << "UIWebView: perfil temporario ainda ocupado; preservado para "
               "limpeza posterior.\n";
}
void run(const std::shared_ptr<State> &state) {
  bool com = false;
  try {
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    check(init, "COM STA");
    com = true;
    state->profileBase = fs::temp_directory_path() / L"JLScript-ui-v3";
    fs::create_directories(state->profileBase);
    if ((GetFileAttributesW(state->profileBase.c_str()) &
         FILE_ATTRIBUTE_REPARSE_POINT) ||
        fs::is_symlink(fs::symlink_status(state->profileBase)))
      throw std::runtime_error(
          "UIWebViewError: diretorio temporario nao confiavel.");
    state->profile =
        state->profileBase / fs::u8path("session-" + randomToken());
    if (!fs::create_directory(state->profile))
      throw std::runtime_error("UIWebViewError: perfil isolado nao criado.");
    static const bool registered = [] {
      WNDCLASSEXW c{};
      c.cbSize = sizeof(c);
      c.lpfnWndProc = procedure;
      c.hInstance = GetModuleHandleW(nullptr);
      c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
      c.lpszClassName = L"JLScriptWebUIWindowV3";
      return RegisterClassExW(&c) ||
             GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }();
    if (!registered)
      throw std::runtime_error("UIWebViewError: classe Win32 indisponivel.");
    state->current = state->initial;
    RECT bounds{0, 0, state->initial.width, state->initial.height};
    AdjustWindowRectEx(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND host = CreateWindowExW(
        0, L"JLScriptWebUIWindowV3", wide(state->initial.title).c_str(),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
        bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr,
        nullptr, GetModuleHandleW(nullptr), state.get());
    if (!host)
      throw std::runtime_error("UIWebViewError: janela nao criada.");
    state->host = host;
    if (state->initial.development) {
      UIPreviewBrand::decorate(host);
      state->workspace = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
          0, 56, 1, 1, host, nullptr, GetModuleHandleW(nullptr), nullptr);
      if (!state->workspace) throw std::runtime_error("UIWebViewError: workspace nao criado.");
    }
    state->surface = CreateWindowExW(
        WS_EX_CONTROLPARENT, L"STATIC", L"JLScript Web Document",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 1, 1, state->workspace ? state->workspace : host, nullptr,
        GetModuleHandleW(nullptr), nullptr);
    if (!state->surface)
      throw std::runtime_error("UIWebViewError: superficie nao criada.");
    if (state->initial.development)
      state->chrome = std::make_unique<UIPreviewChrome>(
          host, state->surface, state->viewport, state->preview,
          state->initial.generatedBody,
          [weak = std::weak_ptr<State>(state)](bool) {
            if (auto s = weak.lock())
              configure(s, false);
          },
          [weak = std::weak_ptr<State>(state)] {
            if (auto s = weak.lock())
              s->receive({Incoming::Kind::Reload, {}, {}});
          });
    if (state->chrome)
      state->chrome->setWebFactory(
          [weak = std::weak_ptr<State>(state)](HWND surface, std::function<void(UINT)> action,
              std::function<std::wstring()> snapshot, UIPreviewPanel::WebStatus status) {
            if (auto current = weak.lock(); current && !current->closing)
              openStudio(current, surface, std::move(action), std::move(snapshot), std::move(status));
          });
    configure(state, !state->restored);
    ShowWindow(host, SW_SHOW);
    UpdateWindow(host);
    if (state->restoreFullscreen)
      toggleFullscreen(state);
    std::weak_ptr<State> weak = state;
    auto *environmentReady =
        stateHandler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                     HRESULT, ICoreWebView2Environment *>(
            state, L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}",
            [weak](HRESULT error, ICoreWebView2Environment *environment) {
              auto s = weak.lock();
              if (!s || s->closing)
                return S_OK;
              try {
                check(error, "create environment");
                if (!environment)
                  throw std::runtime_error("UIWebViewError: ambiente vazio.");
                s->environment.reset(environment, true);
                try {
                  startStudioController(s);
                } catch (const std::exception &error) {
                  failStudio(*s, error.what());
                }

                auto *controllerReady = stateHandler<
                    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                    HRESULT, ICoreWebView2Controller *>(
                    s, L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}",
                    [weak](HRESULT result,
                           ICoreWebView2Controller *controller) {
                      auto current = weak.lock();
                      if (!current || current->closing)
                        return S_OK;
                      try {
                        check(result, "create controller");
                        if (!controller)
                          throw std::runtime_error(
                              "UIWebViewError: controller vazio.");
                        current->controller.reset(controller, true);
                        check(controller->get_CoreWebView2(current->web.out()),
                              "core webview");
                        configure(current, false);
                        install(current);
                      } catch (...) {
                        current->fail(std::current_exception());
                      }
                      return S_OK;
                    });
                HRESULT result = environment->CreateCoreWebView2Controller(
                    s->surface, controllerReady);
                controllerReady->Release();
                check(result, "controller request");
              } catch (...) {
                s->fail(std::current_exception());
              }
              return S_OK;
            });
    HRESULT result = loader().create(nullptr, state->profile.c_str(), nullptr,
                                     environmentReady);
    environmentReady->Release();
    check(result, "environment request");
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);
    MSG message{};
    while (IsWindow(host) && !state->closing) {
      if (!state->ready && std::chrono::steady_clock::now() > deadline)
        throw std::runtime_error(
            "UIWebViewError: timeout ao iniciar WebView2.");
      checkStudioDeadline(*state);
      auto status = MsgWaitForMultipleObjectsEx(0, nullptr, 20, QS_ALLINPUT,
                                                MWMO_INPUTAVAILABLE);
      if (status == WAIT_FAILED)
        throw std::runtime_error("UIWebViewError: loop Win32 falhou.");
      while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
          state->closing = true;
          break;
        }
        if (message.message == WM_KEYDOWN && message.wParam == VK_F11) {
          if (!(static_cast<unsigned long long>(message.lParam) & (1ULL << 30)))
            toggleFullscreen(state);
          continue;
        }
        if (state->chrome && message.message == WM_KEYDOWN &&
            message.wParam == 'D' && (GetKeyState(VK_CONTROL) & 0x8000) &&
            (GetKeyState(VK_SHIFT) & 0x8000)) {
          state->chrome->toggle();
          continue;
        }
        if (state->chrome && state->chrome->translate(message))
          continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
    }
  } catch (...) {
    state->fail(std::current_exception());
  }
  state->closing = true;
  HANDLE browserProcess = nullptr;
  if (state->web) {
    UINT32 browserId = 0;
    if (SUCCEEDED(state->web->get_BrowserProcessId(&browserId)) && browserId)
      browserProcess = OpenProcess(SYNCHRONIZE, FALSE, browserId);
    if (state->navigationToken.value)
      state->web->remove_NavigationStarting(state->navigationToken);
    if (state->resourceToken.value)
      state->web->remove_WebResourceRequested(state->resourceToken);
    if (state->messageToken.value)
      state->web->remove_WebMessageReceived(state->messageToken);
    if (state->permissionToken.value)
      state->web->remove_PermissionRequested(state->permissionToken);
    if (state->popupToken.value)
      state->web->remove_NewWindowRequested(state->popupToken);
    if (state->completedToken.value)
      state->web->remove_NavigationCompleted(state->completedToken);
    if (state->processToken.value)
      state->web->remove_ProcessFailed(state->processToken);
  }
  releaseStudio(state->studio);
  state->chrome.reset();
  if (state->controller) {
    if (state->acceleratorToken.value)
      state->controller->remove_AcceleratorKeyPressed(state->acceleratorToken);
    state->controller->Close();
  }
  state->web.reset();
  state->controller.reset();
  state->environment.reset();
  HWND host = state->host.exchange(nullptr);
  if (host && IsWindow(host))
    DestroyWindow(host);
  if (com)
    CoUninitialize();
  // The dedicated browser process may release its profile after the COM
  // controller closes. Wait only for that process, without killing anything.
  if (browserProcess) {
    WaitForSingleObject(browserProcess, 3000);
    CloseHandle(browserProcess);
  }
  cleanProfile(state);
  state->done = true;
  state->wake.notify_all();
}
struct Presentation {
  UIViewport viewport;
  UIPreviewSettings preview;
  bool fullscreen = false;
};
class WebRenderer final : public UIRenderer {
  std::shared_ptr<RendererProbe> probe;
  std::shared_ptr<State> state;
  std::thread gui;
  Document document;
  std::string session;
  std::thread::id owner;
  void shutdown() {
    if (state) {
      state->closing = true;
      if (auto window = state->host.load())
        PostMessageW(window, WM_CLOSE, 0, 0);
      state->wake.notify_all();
    }
    if (gui.joinable())
      gui.join();
    state.reset();
  }

public:
  explicit WebRenderer(std::shared_ptr<RendererProbe> value)
      : probe(std::move(value)) {}
  ~WebRenderer() override { shutdown(); }
  void close() override {
    if (state) {
      state->closing = true;
      if (auto window = state->host.load())
        PostMessageW(window, WM_CLOSE, 0, 0);
      state->wake.notify_all();
    }
  }
  void update(const UIWindowSpec &spec) override {
    if (!state || state->closing)
      return;
    if (std::this_thread::get_id() != owner)
      throw std::runtime_error(
          "UIWebViewError: update deve executar no owner do interpretador.");
    auto next = build(spec, session, &document);
    const auto script = updateScript(next);
    document = std::move(next);
    state->enqueue(
        {Command::Kind::Update, script, options(spec, document.generatedBody)});
  }
  void open(const UIWindowSpec &spec) override try {
    if (state)
      throw std::runtime_error("UIWebViewError: janela ja aberta.");
    std::string reason;
    if (!webViewAvailable(reason))
      throw std::runtime_error(
          "UIWebViewUnavailable: " + reason +
          ". Instale Microsoft Edge WebView2 Runtime ou selecione win32.");
    owner = std::this_thread::get_id();
    session = randomToken();
    document = build(spec, session);
    state = std::make_shared<State>();
    state->html = document.html;
    state->url = document.url;
    state->initial = options(spec, document.generatedBody);
    state->probe = probe;
    if (auto *previous = RuntimePreview::current())
      if (const auto *saved =
              std::any_cast<Presentation>(&previous->presentation)) {
        state->viewport = saved->viewport;
        state->preview = saved->preview;
        state->restoreFullscreen = saved->fullscreen;
        state->restored = true;
      }
    auto active = state;
    gui = std::thread([active] { run(active); });
    bool reload = false;
    try {
      RuntimePreview::Attachment commands([&](RuntimePreview::Action action) {
        if (action == RuntimePreview::Action::Reset)
          active->enqueue({Command::Kind::Reset, {}, {}});
        else {
          reload = action == RuntimePreview::Action::Reload;
          close();
        }
      });
      while (!active->done) {
        if (TimeRuntime::paradaFoiSolicitada())
          close();
        if (RuntimePreview::host().service)
          RuntimePreview::host().service();
        if (spec.service)
          spec.service();
        std::deque<Incoming> messages;
        {
          std::unique_lock<std::mutex> lock(active->mutex);
          active->wake.wait_for(lock, std::chrono::milliseconds(10), [&] {
            return active->done || !active->incoming.empty();
          });
          messages.swap(active->incoming);
        }
        for (const auto &message : messages) {
          if (active->closing)
            break;
          if (message.kind == Incoming::Kind::Reload) {
            reload = true;
            close();
            break;
          }
          if (message.kind == Incoming::Kind::Validation) {
            auto report = jsonParsear(message.data);
            const bool valid =
                report.tipo == ValueType::OBJECT && report.objeto &&
                report.objeto->existe("ok") &&
                report.objeto->obter("ok").tipo == ValueType::BOOLEAN &&
                report.objeto->obter("ok").booleano;
            if (!valid) {
              std::string detail =
                  "Documento/CSS nao validado pelo motor visual.";
              if (report.tipo == ValueType::OBJECT && report.objeto &&
                  report.objeto->existe("error")) {
                auto value = report.objeto->obter("error");
                if (value.tipo == ValueType::STRING)
                  detail = value.texto.substr(0, 1024);
              }
              throw JLRuntimeError(JLErrorCode::UI_RENDERER,
                                   "UIWebViewError: " + detail, "ui.open");
            }
            continue;
          }
          if (message.kind == Incoming::Kind::Probe) {
            if (probe && probe->receive) {
              auto weak = std::weak_ptr<State>(active);
              probe->receive(message.data, [weak](const std::string &script) {
                if (auto s = weak.lock())
                  s->enqueue({Command::Kind::Script, script, {}});
              });
            }
            continue;
          }
          try {
            auto event = parseMessage(document, message.source, message.data);
            if (!event)
              continue;
            auto node = document.nodes.find(event->node);
            if (node == document.nodes.end())
              continue;
            auto value = eventValue(document, *event);
            auto found = node->second->events.find(event->type);
            if (found != node->second->events.end()) {
              auto callback = found->second;
              jls::cancellation::Scope cancellation(active->callbackCancelled);
              callback(value);
            }
          } catch (const jls::cancellation::Cancelled &) {
            if (!active->closing)
              throw;
          } catch (const std::exception &error) {
            std::cerr << "[ JLScript UI ] Erro no callback: " << error.what()
                      << '\n';
          }
        }
      }
    } catch (...) {
      shutdown();
      throw;
    }
    auto error = active->failure;
    shutdown();
    if (auto *current = RuntimePreview::current())
      current->presentation =
          Presentation{active->viewport, active->preview, active->fullscreen};
    if (error)
      std::rethrow_exception(error);
    if (reload) {
      StyleRegistry::reset();
      throw RuntimePreview::ReloadRequested{};
    }
  } catch (const JLRuntimeError &) {
    throw;
  } catch (const std::exception &error) {
    throw JLRuntimeError(JLErrorCode::UI_RENDERER, error.what(), "ui.open");
  }
};
} // namespace
bool webViewAvailable(std::string &reason) {
  auto &api = loader();
  if (!api.reason.empty()) {
    reason = api.reason;
    return false;
  }
  TaskText version;
  HRESULT result = api.version(nullptr, &version.value);
  if (FAILED(result) || !version.value) {
    reason = "Microsoft Edge WebView2 Runtime nao instalado";
    return false;
  }
  reason.clear();
  return true;
}
std::unique_ptr<UIRenderer>
createWebViewRenderer(std::shared_ptr<RendererProbe> probe) {
  return std::make_unique<WebRenderer>(std::move(probe));
}
} // namespace UIWeb
#else
namespace UIWeb {
bool webViewAvailable(std::string &reason) {
  reason = "backend WebView2 nao foi compilado para este sistema";
  return false;
}
std::unique_ptr<UIRenderer>
createWebViewRenderer(std::shared_ptr<RendererProbe>) {
  throw std::runtime_error(
      "UIWebViewUnavailable: backend WebView2 indisponivel neste build.");
}
} // namespace UIWeb
#endif

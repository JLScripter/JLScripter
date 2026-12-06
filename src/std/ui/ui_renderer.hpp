#pragma once

#include "std/style/style_registry.hpp"
#include "std/ui/ui_device.hpp"
#include "std/ui/ui_element.hpp"
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>

class StyleObject;
class StyleSheet;

enum class UIBackend { Auto, Web, Win32 };

struct UIWindowSpec {
  std::string applicationName;
  std::string title;
  std::shared_ptr<UIElement> root;
  std::shared_ptr<StyleObject> style;
  std::shared_ptr<StyleSheet> sheet;
  UIDevice device = UIDevice::Unspecified;
  UIPlatform platform = UIPlatform::Native;
  UIOrientation orientation = UIOrientation::Auto;
  std::optional<int> viewportWidth;
  std::optional<int> viewportHeight;
  std::string iconPath;
  bool preview = false;
  bool development = true;
  UIBackend backend = UIBackend::Auto;
  StyleRegistry::Snapshot registry;
  // Called only by the renderer's interpreter-owner loop, never its GUI thread.
  std::function<void()> service;
  bool utilityStyles = false;
};

class UIRenderer {
public:
  virtual ~UIRenderer() = default;
  virtual void open(const UIWindowSpec &window) = 0; // blocks until close
  virtual void update(const UIWindowSpec &) {
    throw std::runtime_error(
        "UIRendererError: este backend nao suporta atualizacao dinamica.");
  }
  virtual void close() {
    throw std::runtime_error(
        "UIRendererError: este backend nao suporta fechamento programatico.");
  }
  static std::unique_ptr<UIRenderer>
  create(UIBackend backend = UIBackend::Auto);
};

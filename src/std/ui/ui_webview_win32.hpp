#pragma once
#include "std/ui/ui_renderer.hpp"
#include <functional>
#include <memory>
#include <string>

namespace UIWeb {
// Internal C++ integration-test hook. Never registered as a JLScript API,
// environment variable, DevTools endpoint or web-message command.
struct RendererProbe {
  std::string script;
  std::string screenshotPath;
  std::function<void(const std::string &,
                     const std::function<void(const std::string &)> &)>
      receive;
};
bool webViewAvailable(std::string &reason);
std::unique_ptr<UIRenderer>
createWebViewRenderer(std::shared_ptr<RendererProbe> probe = {});
} // namespace UIWeb

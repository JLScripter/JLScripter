#pragma once
#include "std/ui/ui_renderer.hpp"
#include "std/ui/ui_viewport.hpp"
#include <optional>
#include <string>
#include <unordered_map>

namespace UIWeb {
// Built only on the interpreter owner thread. GUI receives strings, never the
// mutable element tree or a callback to execute on its own thread.
struct Document {
  std::string html;
  std::string treeJson;
  std::string css;
  std::string token;
  std::string url;
  bool generatedBody = true;
  std::unordered_map<std::string, std::shared_ptr<UIElement>> nodes;
  std::unordered_map<const UIElement *, const UIElement *> parents;
};
struct Event {
  std::string node;
  std::string type;
  std::string value;
  std::string key;
  std::vector<std::string> values;
  bool multiple = false;
  bool checked = false;
  int keyCode = 0;
};
Document build(const UIWindowSpec &spec, const std::string &token,
               const Document *previous = nullptr);
std::optional<Event> parseMessage(const Document &document,
                                  const std::string &source,
                                  const std::string &json);
Value eventValue(const Document &document, const Event &event);
void writeDistribution(const UIWindowSpec &spec, const std::string &directory);
std::string staticHtml(const UIWindowSpec &spec);
std::string updateScript(const Document &document);
std::string previewScript(const UIPreviewSettings &settings);
} // namespace UIWeb

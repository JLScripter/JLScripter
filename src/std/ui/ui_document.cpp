#include "std/ui/ui_document.hpp"
#include <stdexcept>

namespace {
std::shared_ptr<UIElement> clone(const std::shared_ptr<UIElement> &source) {
  auto result = std::make_shared<UIElement>(
      source->elementType, source->text, source->attributes,
      std::vector<std::shared_ptr<UIElement>>{}, source->textStyle);
  result->events = source->events;
  result->service = source->service;
  result->sourceDirectory = source->sourceDirectory;
  for (const auto &child : source->children)
    result->children.push_back(clone(child));
  return result;
}
} // namespace
UIDocument UIDocument::create(const std::shared_ptr<UIElement> &source) {
  if (!source || source->elementType != "root")
    throw std::runtime_error(
        "UIElementError: documento exige uma arvore root.");
  UIDocument doc;
  doc.root = clone(source);
  const auto visit = [&](const auto &self,
                         const std::shared_ptr<UIElement> &node,
                         const UIElement *parent) -> void {
    if (node->elementType == "body") {
      if (doc.body || !parent ||
          (parent->elementType != "root" && parent->elementType != "html"))
        throw std::runtime_error("UIElementError: use somente um body, "
                                 "diretamente no documento/html.");
      doc.body = node;
    }
    for (const auto &child : node->children)
      self(self, child, node.get());
  };
  visit(visit, doc.root, nullptr);
  if (doc.body) {
    if (doc.root->children.size() != 1 ||
        (doc.root->children[0] != doc.body &&
         doc.root->children[0]->elementType != "html"))
      throw std::runtime_error("UIElementError: body explicito nao pode ter "
                               "elementos irmaos fora do html.");
    return doc;
  }
  auto parent = doc.root;
  if (parent->children.size() == 1 &&
      parent->children[0]->elementType == "html")
    parent = parent->children[0];
  doc.unwrapped = parent->children;
  doc.body = std::make_shared<UIElement>(
      "body", "", std::unordered_map<std::string, Value>{}, doc.unwrapped);
  // Keep the synthetic root; automatic body is a real visual node below it.
  doc.wrapperParent = parent;
  doc.generatedBody = true;
  doc.setAutomaticBody(true);
  return doc;
}
void UIDocument::setAutomaticBody(bool enabled) {
  if (generatedBody)
    wrapperParent->children =
        enabled ? std::vector<std::shared_ptr<UIElement>>{body} : unwrapped;
}

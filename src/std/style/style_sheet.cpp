#include "std/style/style_sheet.hpp"
#include "std/style/style_registry.hpp"
#include <algorithm>
#include <sstream>
#include <unordered_set>

std::shared_ptr<StyleObject>
StyleSheet::resolve(const std::string &element, const std::string &classes,
                    const std::string &id,
                    const std::shared_ptr<StyleObject> &direct,
                    const std::unordered_set<std::string> &states) const {
  std::istringstream input(classes);
  std::unordered_set<std::string> tokens;
  for (std::string token; input >> token;)
    tokens.insert(token);
  std::shared_ptr<StyleObject> result;
  // CSS specificity: pseudo classes have class-level specificity. Source order
  // resolves ties; the order of tokens in the class attribute has no effect.
  const auto specificity = [](const Rule &rule) {
    return (rule.selector == Selector::Id      ? 100
            : rule.selector == Selector::Class ? 10
                                               : 1) +
           (rule.pseudo.empty() ? 0 : 10);
  };
  std::vector<const Rule *> matching;
  for (const auto &rule : rules)
    if ((rule.pseudo.empty() || states.count(rule.pseudo)) &&
        ((rule.selector == Selector::Element && rule.name == element) ||
         (rule.selector == Selector::Class && tokens.count(rule.name)) ||
         (rule.selector == Selector::Id && !id.empty() && rule.name == id)))
      matching.push_back(&rule);
  std::stable_sort(matching.begin(), matching.end(),
                   [&](const Rule *left, const Rule *right) {
                     return specificity(*left) < specificity(*right);
                   });
  for (const auto *rule : matching)
    result = StyleRegistry::compose(result, rule->style);
  return StyleRegistry::compose(result, direct);
}

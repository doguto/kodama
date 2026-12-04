#include <algorithm>
#include <iterator>

#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

bool FlattenNestedControls::apply(std::unique_ptr<ir::Node>& node) {
  auto* control = as<ir::Control>(*node);
  if (!control || !is_sequential(control->kind)) return false;

  auto same_kind = [&](const std::unique_ptr<ir::Node>& child) {
    auto* nested = as<ir::Control>(*child);
    return nested && nested->kind == control->kind;
  };

  if (std::none_of(control->children.begin(), control->children.end(), same_kind)) return false;

  std::vector<std::unique_ptr<ir::Node>> flattened;
  for (auto& child : control->children) {
    if (!same_kind(child)) {
      flattened.push_back(std::move(child));
      continue;
    }

    auto& grandchildren = as<ir::Control>(*child)->children;
    flattened.insert(flattened.end(), std::make_move_iterator(grandchildren.begin()), std::make_move_iterator(grandchildren.end()));
  }

  control->children = std::move(flattened);
  return true;
}

}  // namespace kodama::rules

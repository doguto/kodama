#include "builder/optimizer/flatten_optimizer.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

#include "builder/helper/control_kind_helper.hpp"

namespace kodama::builder {

bool FlattenOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = ir::as<ir::Control>(*node);
  if (!control || !is_sequential(control->kind)) return false;

  auto same_kind = [&](const std::unique_ptr<ir::Node>& child) {
    auto* nested = ir::as<ir::Control>(*child);
    return nested && nested->kind == control->kind;
  };

  auto& children = control->children;
  if (std::none_of(children.begin(), children.end(), same_kind)) return false;

  std::vector<std::unique_ptr<ir::Node>> flattened;
  for (auto& child : children) {
    if (!same_kind(child)) {
      flattened.push_back(std::move(child));
      continue;
    }

    auto& grandchildren = ir::as<ir::Control>(*child)->children;
    flattened.insert(flattened.end(), std::make_move_iterator(grandchildren.begin()), std::make_move_iterator(grandchildren.end()));
  }

  children = std::move(flattened);
  return true;
}

}  // namespace kodama::builder

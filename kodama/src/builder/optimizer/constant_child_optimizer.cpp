#include "builder/optimizer/constant_child_optimizer.hpp"

#include <optional>

#include "builder/helper/control_kind_helper.hpp"
#include "builder/helper/replace_node_helper.hpp"

namespace kodama::builder {

bool ConstantChildOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = ir::as<ir::Control>(*node);
  if (!control || !is_sequential(control->kind)) return false;

  const Status continue_status = continue_status_of(control->kind);
  auto& children = control->children;
  bool changed = false;

  for (size_t index = 0; index < children.size();) {
    const std::optional<Status> constant = constant_status(*children[index]);

    if (constant == continue_status) {
      children.erase(children.begin() + (long)index);
      changed = true;
      continue;
    }

    // 止める定数。後ろの子には届かない
    if (constant) {
      changed |= children.size() != index + 1;
      children.resize(index + 1);
      break;
    }

    index++;
  }

  if (children.empty()) {
    node = replace_with_constant_node(continue_status, *control);
    return true;
  }

  return changed;
}

}  // namespace kodama::builder

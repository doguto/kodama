#include <optional>

#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

bool PruneConstantChildren::apply(std::unique_ptr<ir::Node>& node) {
  auto* control = as<ir::Control>(*node);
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
      changed |= index + 1 < children.size();
      children.resize(index + 1);
      break;
    }

    index++;
  }

  if (children.empty()) node = make_constant(continue_status, *node);

  return changed;
}

}  // namespace kodama::rules

#include "builder/optimizer/constant_child_optimizer.hpp"

#include "builder/ir/constant.hpp"
#include "builder/ir/control.hpp"
#include "core/as.hpp"

namespace kodama::builder {

bool ConstantChildOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = as<ir::Control>(*node);
  if (!control) return false;

  // 子がこれを返す間は続け、逆の結果で止まる
  const Status continue_status = control->kind == ir::ControlKind::Fallback ? Status::Failure : Status::Success;
  auto& children = control->children;
  bool changed = false;

  for (size_t index = 0; index < children.size();) {
    auto* constant = as<ir::Constant>(*children[index]);

    if (!constant) {
      index++;
      continue;
    }

    if (constant->status == continue_status) {
      children.erase(children.begin() + (long)index);
      changed = true;
      continue;
    }

    // 止める定数。後ろの子には届かない
    changed |= children.size() != index + 1;
    children.resize(index + 1);
    break;
  }

  if (children.empty()) {
    node = std::make_unique<ir::Constant>(control->name, control->location, continue_status);
    return true;
  }

  return changed;
}

}  // namespace kodama::builder

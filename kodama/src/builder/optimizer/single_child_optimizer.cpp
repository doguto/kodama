#include "builder/optimizer/single_child_optimizer.hpp"

#include "builder/helper/control_kind_helper.hpp"

namespace kodama::builder {

bool SingleChildOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = ir::as<ir::Control>(*node);
  if (!control || control->children.size() != 1) return false;
  if (!is_sequential(control->kind) && !is_parallel(control->kind)) return false;

  node = std::move(control->children.front());
  return true;
}

}  // namespace kodama::builder

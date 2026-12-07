#include "builder/optimizer/literal_branch_optimizer.hpp"

#include "builder/helper/expression_helper.hpp"

namespace kodama::builder {

bool LiteralBranchOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* control = ir::as<ir::Control>(*node);
  if (!control || control->kind != Kind::IfElse) return false;

  const bool* value = literal_boolean(*control->cases.front());
  if (!value) return false;

  node = std::move(*value ? control->children.front() : control->children.back());
  return true;
}

}  // namespace kodama::builder

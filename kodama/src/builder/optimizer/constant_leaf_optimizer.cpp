#include "builder/optimizer/constant_leaf_optimizer.hpp"

#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

bool ConstantLeafOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  const ir::Action* action = ir::as<ir::Action>(*node);
  if (!action) return false;

  const NodeSchema* schema = catalog_.find(action->type);
  if (!schema || !schema->has_no_effect()) return false;

  node = replace_with_constant_node(*schema->constant, *node);
  return true;
}

}  // namespace kodama::builder

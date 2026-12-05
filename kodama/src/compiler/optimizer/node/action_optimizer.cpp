#include "compiler/optimizer/node/action_optimizer.hpp"

#include "compiler/optimizer/condition_helper.hpp"

namespace kodama::optimizer {

std::unique_ptr<ir::Node> ActionOptimizer::rebuild(std::unique_ptr<ir::Action> node) const {
  const NodeSchema* schema = catalog_.find(node->type);
  if (schema && schema->constant) return make_constant(*schema->constant, *node);
  return node;
}

}  // namespace kodama::optimizer

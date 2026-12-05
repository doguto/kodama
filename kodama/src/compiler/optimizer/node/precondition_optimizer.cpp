#include "compiler/optimizer/node/precondition_optimizer.hpp"

#include "compiler/optimizer/condition_helper.hpp"
#include "compiler/optimizer/node_optimizer.hpp"
#include "script/fold.hpp"

namespace kodama::optimizer {

std::unique_ptr<ir::Node> PreconditionOptimizer::rebuild(std::unique_ptr<ir::Decorator> node) const {
  node->child = NodeOptimizer(catalog_).rebuild(std::move(node->child));
  fold_constants(node->condition);

  const bool* value = script::literal_boolean(node->condition->condition);
  if (!value) return node;
  if (*value) return std::move(node->child);
  return make_constant(static_cast<Status>(node->second_parameter), *node);
}

}  // namespace kodama::optimizer

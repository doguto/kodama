#include "builder/optimizer/node/precondition_optimizer.hpp"

#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/replace_node_helper.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> PreconditionOptimizer::optimize(std::unique_ptr<ir::Decorator> node) const {
  node->child = NodeOptimizer(catalog_).optimize(std::move(node->child));
  ScriptFoldOptimizer().optimize(node->condition);

  const bool* value = literal_boolean(node->condition->condition);
  if (!value) return node;
  if (*value) return std::move(node->child);
  return replace_with_constant_node(static_cast<Status>(node->second_parameter), *node);
}

}  // namespace kodama::builder

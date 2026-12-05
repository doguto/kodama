#include "builder/optimizer/node/script_optimizer.hpp"

#include "builder/optimizer/replace_node_helper.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptOptimizer::optimize(std::unique_ptr<ir::Script> node) const {
  ScriptFoldOptimizer().optimize(node->code);

  if (!node->code->is_condition) return node;
  const bool* value = literal_boolean(node->code->condition);
  if (!value) return node;
  return replace_with_constant_node(*value ? Status::Success : Status::Failure, *node);
}

}  // namespace kodama::builder

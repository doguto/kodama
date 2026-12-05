#include "builder/optimizer/node/action_optimizer.hpp"

#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ActionOptimizer::optimize(std::unique_ptr<ir::Action> node) const {
  const NodeSchema* schema = catalog_.find(node->type);

  // 常に特定の Status を返し特に処理を行っていない Node (AlwaysSuccess 等) は定数ノードとして記録する
  if (schema && schema->has_no_effect()) return replace_with_constant_node(*schema->constant, *node);
  return node;
}

}  // namespace kodama::builder

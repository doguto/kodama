#include "builder/optimizer/node/if_optimizer.hpp"

#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/replace_node_helper.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> IfOptimizer::optimize(std::unique_ptr<ir::Decorator> node) const {
  node->child = NodeOptimizer(catalog_).optimize(std::move(node->child));
  ScriptFoldOptimizer().optimize(node->condition);

  const bool* value = literal_boolean(node->condition->condition);
  if (!value) return node;
  if (!*value) return replace_with_constant_node(static_cast<Status>(node->second_parameter), *node);
  if (node->kind == Kind::If || node->parameter == 1) return std::move(node->child);

  // 条件がいつも真の While は、子が Success の間 loop_count 回入り直すだけなので Repeat と同じ
  node->kind = Kind::Repeat;
  node->condition = nullptr;
  node->second_parameter = 0;
  return node;
}

}  // namespace kodama::builder

#include "builder/optimizer/node/if_else_optimizer.hpp"

#include "builder/optimizer/condition_helper.hpp"
#include "builder/optimizer/node_optimizer.hpp"
#include "script/fold.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> IfElseOptimizer::optimize(std::unique_ptr<ir::Control> node) const {
  for (auto& child : node->children) child = NodeOptimizer(catalog_).optimize(std::move(child));
  fold_constants(node->cases.front());

  const bool* value = script::literal_boolean(node->cases.front()->condition);
  if (!value) return node;
  return std::move(*value ? node->children.front() : node->children.back());
}

}  // namespace kodama::builder

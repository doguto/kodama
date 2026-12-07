#include "builder/optimizer/node/script_optimizer.hpp"

#include "builder/optimizer/script_fold_optimizer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptOptimizer::optimize(std::unique_ptr<ir::Script> node) const {
  ScriptFoldOptimizer().optimize(node->statements);
  return node;
}

}  // namespace kodama::builder

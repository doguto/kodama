#include "builder/optimizer/node/script_optimizer.hpp"

#include "builder/optimizer/condition_helper.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptOptimizer::optimize(std::unique_ptr<ir::Script> node) const {
  fold_constants(node->code);
  return node;
}

}  // namespace kodama::builder

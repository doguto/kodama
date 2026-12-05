#include "compiler/optimizer/node/script_optimizer.hpp"

#include "compiler/optimizer/condition_helper.hpp"

namespace kodama::optimizer {

std::unique_ptr<ir::Node> ScriptOptimizer::rebuild(std::unique_ptr<ir::Script> node) const {
  fold_constants(node->code);
  return node;
}

}  // namespace kodama::optimizer

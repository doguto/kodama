#include "builder/optimizer/node/script_optimizer.hpp"

#include "builder/optimizer/condition_helper.hpp"
#include "script/fold.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> ScriptOptimizer::optimize(std::unique_ptr<ir::Script> node) const {
  fold_constants(node->code);

  if (!node->code->is_condition) return node;
  const bool* value = script::literal_boolean(node->code->condition);
  if (!value) return node;
  return make_constant(*value ? Status::Success : Status::Failure, *node);
}

}  // namespace kodama::builder

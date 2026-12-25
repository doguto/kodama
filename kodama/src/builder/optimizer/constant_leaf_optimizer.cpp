#include "builder/optimizer/constant_leaf_optimizer.hpp"

#include "builder/ir/action.hpp"
#include "builder/ir/constant.hpp"
#include "core/as.hpp"

namespace kodama::builder {

bool ConstantLeafOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* action = as<ir::Action>(*node);
  if (!action) return false;

  const ComponentSchema* schema = registry_.find(action->type);
  if (!schema || !schema->constant) return false;

  node = std::make_unique<ir::Constant>(action->name, action->location, *schema->constant);
  return true;
}

}  // namespace kodama::builder

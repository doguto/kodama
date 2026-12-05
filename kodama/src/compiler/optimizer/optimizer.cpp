#include "compiler/optimizer/optimizer.hpp"

#include "compiler/optimizer/tree_optimizer.hpp"

namespace kodama {

void Optimizer::optimize(ir::Module& module) const {
  auto entry = module.trees.find(module.entry);
  if (entry == module.trees.end()) return;

  optimizer::TreeOptimizer(catalog_, blackboard_).optimize(entry->second);
}

}  // namespace kodama

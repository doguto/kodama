#include "builder/optimizer/optimizer.hpp"

#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/slot_layout_optimizer.hpp"

namespace kodama::builder {

void Optimizer::optimize(ir::Module& module) const {
  const auto entry = module.trees.find(module.entry);
  if (entry == module.trees.end()) return;

  auto& tree = entry->second;
  tree.root = NodeOptimizer(catalog_).optimize(std::move(tree.root));
  SlotLayoutOptimizer(blackboard_).optimize(tree);
}

}  // namespace kodama::builder

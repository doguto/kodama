#include "builder/optimizer/optimizer.hpp"

#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/slot_layout_optimizer.hpp"

namespace kodama::builder {

void Optimizer::optimize(ir::Tree& tree) const {
  tree.root = NodeOptimizer(catalog_).optimize(std::move(tree.root));
  SlotLayoutOptimizer(blackboard_).optimize(tree);
}

}  // namespace kodama::builder

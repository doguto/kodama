#include "builder/optimizer/tree_optimizer.hpp"

#include "builder/optimizer/node_optimizer.hpp"
#include "builder/optimizer/slot_layout_optimizer.hpp"

namespace kodama::optimizer {

void TreeOptimizer::optimize(ir::Tree& tree) const {
  tree.root = NodeOptimizer(catalog_).rebuild(std::move(tree.root));
  SlotLayoutOptimizer(blackboard_).optimize(tree);
}

}  // namespace kodama::optimizer

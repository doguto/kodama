#include "compiler/optimizer/slot_layout_optimizer.hpp"

#include <algorithm>

namespace kodama::optimizer {

void SlotLayoutOptimizer::optimize(ir::Tree& tree) const {
  tree.slot_layout.clear();
  for (auto& [key, type] : tree.keys) {
    if (!blackboard_.has(key)) tree.slot_layout.emplace_back(key, type);
  }

  // アラインメントの大きい型から並べて、隙間を減らす
  std::stable_sort(tree.slot_layout.begin(), tree.slot_layout.end(),
                   [](auto& left, auto& right) { return left.second->alignment > right.second->alignment; });
}

}  // namespace kodama::optimizer

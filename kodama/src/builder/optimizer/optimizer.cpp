#include "builder/optimizer/optimizer.hpp"

#include "builder/ir/multiple_children_node.hpp"
#include "builder/ir/single_child_node.hpp"
#include "builder/optimizer/constant_child_optimizer.hpp"
#include "builder/optimizer/constant_leaf_optimizer.hpp"
#include "builder/optimizer/expired_timeout_optimizer.hpp"
#include "builder/optimizer/flatten_optimizer.hpp"
#include "builder/optimizer/literal_case_optimizer.hpp"
#include "builder/optimizer/literal_condition_optimizer.hpp"
#include "builder/optimizer/script_fold_optimizer.hpp"
#include "builder/optimizer/script_merge_optimizer.hpp"
#include "builder/optimizer/single_child_optimizer.hpp"
#include "builder/optimizer/slot_layout_optimizer.hpp"
#include "builder/optimizer/status_map_optimizer.hpp"
#include "builder/optimizer/sync_group_optimizer.hpp"
#include "builder/optimizer/transparent_decorator_optimizer.hpp"

namespace kodama::builder {

void Optimizer::optimize(ir::Tree& tree) const {
  optimize(tree.root);

  // 書き換えが済んだ木で、すぐ終わる子をまとめる。まとめたあとはほかの Optimizer に見せない
  SyncGroupOptimizer(registry_).optimize(tree.root);
  SlotLayoutOptimizer(blackboard_).optimize(tree);
}

void Optimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* parent = dynamic_cast<ir::SingleChildNode*>(node.get())) optimize(parent->child);
  if (auto* parent = dynamic_cast<ir::MultipleChildrenNode*>(node.get())) {
    for (auto& child : parent->children) optimize(child);
  }

  while (rewrite(node)) {
  }
}

// 順番に意味がある。条件を畳んでから分岐を外し、子の入れ子を開いてから定数の子を外し、
// 定数が消えて隣り合った Script をまとめ、最後に子が1つになった制御ノードを外す
bool Optimizer::rewrite(std::unique_ptr<ir::Node>& node) const {
  bool changed = false;
  changed |= ConstantLeafOptimizer(registry_).optimize(node);
  changed |= ScriptFoldOptimizer().optimize(node);
  changed |= LiteralConditionOptimizer().optimize(node);
  changed |= LiteralCaseOptimizer().optimize(node);
  changed |= TransparentDecoratorOptimizer().optimize(node);
  changed |= ExpiredTimeoutOptimizer().optimize(node);
  changed |= StatusMapOptimizer().optimize(node);
  changed |= FlattenOptimizer().optimize(node);
  changed |= ConstantChildOptimizer().optimize(node);
  changed |= ScriptMergeOptimizer().optimize(node);
  changed |= SingleChildOptimizer().optimize(node);
  return changed;
}

}  // namespace kodama::builder

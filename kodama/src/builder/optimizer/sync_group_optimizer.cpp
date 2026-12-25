#include "builder/optimizer/sync_group_optimizer.hpp"

#include <iterator>
#include <vector>

#include "builder/ir/action.hpp"
#include "builder/ir/constant.hpp"
#include "builder/ir/control.hpp"
#include "builder/ir/script.hpp"
#include "builder/ir/single_child_node.hpp"
#include "core/as.hpp"

namespace kodama::builder {

using ir::ControlKind;

namespace {

ControlKind sync_kind_of(const ControlKind kind) { return kind == ControlKind::Fallback ? ControlKind::SyncFallback : ControlKind::SyncSequence; }

}  // namespace

void SyncGroupOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* parent = dynamic_cast<ir::SingleChildNode*>(node.get())) optimize(parent->child);
  if (auto* parent = dynamic_cast<ir::MultipleChildrenNode*>(node.get())) {
    for (auto& child : parent->children) optimize(child);
  }

  auto* control = as<ir::Control>(*node);
  if (!control) return;
  if (control->kind != ControlKind::Sequence && control->kind != ControlKind::Fallback) return;

  // 子が全部すぐ終わるなら、このノードをまとめたものにする
  bool all_sync = true;
  for (auto& child : control->children) all_sync = all_sync && is_sync(*child);
  if (all_sync) {
    control->kind = sync_kind_of(control->kind);
    return;
  }

  // 2つ以上続くところだけ包む
  std::vector<std::unique_ptr<ir::Node>> grouped;
  auto& children = control->children;
  for (size_t first = 0; first < children.size();) {
    size_t last = first;
    while (last < children.size() && is_sync(*children[last])) last++;

    if (last - first >= 2) {
      std::vector<std::unique_ptr<ir::Node>> members(
          std::make_move_iterator(children.begin() + (long)first), std::make_move_iterator(children.begin() + (long)last));
      const Location location = members.front()->location;
      grouped.push_back(std::make_unique<ir::Control>(control->name, location, sync_kind_of(control->kind), std::move(members)));

      first = last;
      continue;
    }

    for (; first < last; first++) grouped.push_back(std::move(children[first]));
    if (first < children.size()) grouped.push_back(std::move(children[first++]));
  }
  children = std::move(grouped);
}

bool SyncGroupOptimizer::is_sync(const ir::Node& node) const {
  if (as<ir::Script>(node) || as<ir::Constant>(node)) return true;

  if (auto* control = as<ir::Control>(node)) return control->kind == ControlKind::SyncSequence || control->kind == ControlKind::SyncFallback;

  if (auto* action = as<ir::Action>(node)) {
    const ComponentSchema* schema = registry_.find(action->type);
    return schema && schema->category == ComponentCategory::SyncAction;
  }

  return false;
}

}  // namespace kodama::builder

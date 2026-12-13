#include "builder/optimizer/sync_group_optimizer.hpp"

#include <vector>

namespace kodama::builder {

namespace {

Kind sync_kind_of(const Kind kind) { return kind == Kind::Fallback ? Kind::SyncFallback : Kind::SyncSequence; }

}  // namespace

void SyncGroupOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* decorator = ir::as<ir::Decorator>(*node)) optimize(decorator->child);

  auto* control = ir::as<ir::Control>(*node);
  if (!control) return;
  for (auto& child : control->children) optimize(child);

  if (control->kind != Kind::Sequence && control->kind != Kind::Fallback) return;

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
      auto group = std::make_unique<ir::Control>();
      group->kind = sync_kind_of(control->kind);
      group->name = control->name;
      group->location = children[first]->location;
      for (size_t index = first; index < last; index++) group->children.push_back(std::move(children[index]));
      grouped.push_back(std::move(group));
      first = last;
      continue;
    }

    for (; first < last; first++) grouped.push_back(std::move(children[first]));
    if (first < children.size()) grouped.push_back(std::move(children[first++]));
  }
  children = std::move(grouped);
}

bool SyncGroupOptimizer::is_sync(const ir::Node& node) const {
  if (ir::as<ir::Script>(node) || ir::as<ir::Constant>(node)) return true;

  if (auto* control = ir::as<ir::Control>(node)) return control->kind == Kind::SyncSequence || control->kind == Kind::SyncFallback;

  if (auto* action = ir::as<ir::Action>(node)) {
    const NodeSchema* schema = catalog_.find(action->type);
    return schema && schema->category == NodeCategory::SyncAction;
  }

  return false;
}

}  // namespace kodama::builder

#include "kodama/tree.hpp"

#include <utility>

#include "kodama/node/builtin.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/script/bind.hpp"

namespace kodama {

Tree::Tree(std::shared_ptr<const TreeDefinition> definition, const Registry& registry, std::shared_ptr<Blackboard> blackboard)
    : definition_(std::move(definition)), blackboard_(std::move(blackboard)) {
  if (!definition_) throw Error("null tree definition");

  leaves_.resize(definition_->leaves.size());

  std::vector<uint32_t> owner(definition_->leaves.size(), 0);
  for (uint32_t node_index = 0; node_index < definition_->size(); node_index++) {
    const Node& node = definition_->nodes[node_index];

    uint32_t count = 0;
    if (node.kind == Kind::Switch) count = (uint32_t)node.parameter;
    else if (node.kind == Kind::Leaf || node.kind == Kind::Precondition || node.kind == Kind::Decorator) count = 1;

    for (uint32_t offset = 0; offset < count; offset++) owner[node.leaf + offset] = node_index;
  }

  for (uint32_t leaf_index = 0; leaf_index < definition_->leaves.size(); leaf_index++) {
    const uint32_t node_index = owner[leaf_index];
    const Node& node = definition_->nodes[node_index];
    const std::string& node_name = definition_->names[node_index];
    const LeafSpecification& specification = definition_->leaves[leaf_index];
    if (specification.code) continue;

    const auto* make = registry.find(specification.type);
    if (!make) make = builtin_registry().find(specification.type);
    if (!make) throw Error(node_name + ": unknown node type '" + specification.type + "'");

    Binder binder(*blackboard_, specification.attributes);
    std::unique_ptr<Leaf> leaf;
    try {
      leaf = (*make)(binder);
    } catch (const Error& error) {
      throw Error(node_name + ": " + error.what());
    }

    const bool is_decorator_leaf = dynamic_cast<Decorator*>(leaf.get()) != nullptr;
    if (node.kind == Kind::Decorator && !is_decorator_leaf) {
      throw Error(node_name + ": '" + specification.type + "' is a leaf and cannot have a child");
    }
    if (node.kind != Kind::Decorator && is_decorator_leaf) {
      throw Error(node_name + ": '" + specification.type + "' is a decorator and needs exactly one child");
    }

    leaf->dependencies = binder.take_dependencies();
    leaf->pure = !is_decorator_leaf && (leaf->pure || binder.pure());
    leaves_[leaf_index] = std::move(leaf);
  }

  // スクリプトはポートの型を使って型検査するので、登録された葉の後に作る
  script::bind_scripts(*definition_, *blackboard_, leaves_);

  invalidation_.initialize(*definition_, leaves_);
  executor_ = std::make_unique<Executor>(*definition_, leaves_, invalidation_, context_);
}

}  // namespace kodama

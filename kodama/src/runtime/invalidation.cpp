#include "kodama/detail/runtime/invalidation.hpp"

#include <algorithm>

namespace kodama {

void Invalidation::initialize(const TreeDefinition& definition, const std::vector<std::unique_ptr<Leaf>>& leaves) {
  unregister();

  const uint32_t node_count = (uint32_t)definition.size();
  dirty_.assign(node_count, 1);
  prefix_end_.assign(node_count, 0);

  for (uint32_t index = 0; index < node_count; index++) {
    if (!is_reactive(definition.nodes[index].kind)) continue;

    auto is_pure_leaf = [&](uint32_t child) {
      const Node& node = definition.nodes[child];
      return node.kind == Kind::Leaf && leaves[node.leaf]->pure;
    };

    uint32_t child = definition.first_child(index);
    while (child < definition.nodes[index].end && is_pure_leaf(child)) {
      for (SlotBase* slot : leaves[definition.nodes[child].leaf]->dependencies) {
        auto& watchers = slot->watchers;
        if (std::find(watchers.begin(), watchers.end(), &dirty_[index]) == watchers.end()) {
          watchers.push_back(&dirty_[index]);
          registered_.emplace_back(slot, &dirty_[index]);
        }
      }

      child = definition.next_sibling(child);
    }

    prefix_end_[index] = child;
  }
}

void Invalidation::unregister() {
  for (auto& [slot, flag] : registered_) {
    auto& watchers = slot->watchers;
    watchers.erase(std::remove(watchers.begin(), watchers.end(), flag), watchers.end());
  }

  registered_.clear();
}

}  // namespace kodama

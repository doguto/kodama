#include "kodama/runtime/invalidation.hpp"

#include <algorithm>

namespace kodama {

void Invalidation::init(const TreeDef& def, const std::vector<std::unique_ptr<Leaf>>& leaves) {
  unregister();
  const uint32_t N = (uint32_t)def.size();
  dirty_.assign(N, 1);
  prefix_end_.assign(N, 0);
  for (uint32_t i = 0; i < N; i++) {
    if (!is_reactive(def.nodes[i].kind)) continue;
    uint32_t c = def.first_child(i);
    while (c < def.nodes[i].end && def.nodes[c].kind == Kind::Leaf && leaves[def.nodes[c].leaf]->pure) {
      for (SlotBase* slot : leaves[def.nodes[c].leaf]->deps) {
        auto& w = slot->watchers;
        if (std::find(w.begin(), w.end(), &dirty_[i]) == w.end()) {
          w.push_back(&dirty_[i]);
          registered_.emplace_back(slot, &dirty_[i]);
        }
      }
      c = def.next_sibling(c);
    }
    prefix_end_[i] = c;
  }
}

void Invalidation::unregister() {
  for (auto& [slot, flag] : registered_) {
    auto& w = slot->watchers;
    w.erase(std::remove(w.begin(), w.end(), flag), w.end());
  }
  registered_.clear();
}

}  // namespace kodama

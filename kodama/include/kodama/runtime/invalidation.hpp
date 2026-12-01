#pragma once
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

// Push-based invalidation of reactive guards. The leading run of pure leaf
// children of a Reactive* node is its "guard prefix"; writing to any slot the
// guards read marks the node dirty. A clean node skips its guards.
class Invalidation {
 public:
  Invalidation() = default;
  Invalidation(const Invalidation&) = delete;
  Invalidation& operator=(const Invalidation&) = delete;
  ~Invalidation() { unregister(); }

  void init(const TreeDef& def, const std::vector<std::unique_ptr<Leaf>>& leaves);

  uint8_t& dirty(uint32_t i) { return dirty_[i]; }
  uint32_t prefix_end(uint32_t i) const { return prefix_end_[i]; }

 private:
  void unregister();
  std::vector<uint8_t> dirty_;          // per node; slots point at these
  std::vector<uint32_t> prefix_end_;    // per node: one past the guard prefix
  std::vector<std::pair<SlotBase*, uint8_t*>> registered_;
};

}  // namespace kodama

#pragma once
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/detail/tree/definition.hpp"

namespace kodama {

// reactive ガードのプッシュ型無効化。Reactive* ノードの先頭から連続する pure な
// リーフの子を「ガードプレフィックス」とし、ガードが読むスロットへの書き込みで
// ノードを dirty にする。dirty でないノードはガードの評価を省く。
class Invalidation {
 public:
  Invalidation() = default;
  Invalidation(const Invalidation&) = delete;
  Invalidation& operator=(const Invalidation&) = delete;
  ~Invalidation() { unregister(); }

  void initialize(const TreeDefinition& definition, const std::vector<std::unique_ptr<Leaf>>& leaves);

  uint8_t& dirty(uint32_t index) { return dirty_[index]; }
  uint32_t prefix_end(uint32_t index) const { return prefix_end_[index]; }

 private:
  void unregister();

  // ノードごと。スロットの watchers がこれを指す
  std::vector<uint8_t> dirty_;

  // ノードごと: ガードプレフィックスの末尾の次
  std::vector<uint32_t> prefix_end_;

  std::vector<std::pair<SlotBase*, uint8_t*>> registered_;
};

}  // namespace kodama

#include "kodama/detail/runtime/memo.hpp"

namespace kodama {

void LeafMemo::initialize(const std::vector<std::unique_ptr<Leaf>>& leaves) {
  const size_t leaf_count = leaves.size();
  valid_.assign(leaf_count, 0);
  status_.assign(leaf_count, Status::Idle);
  offsets_.assign(leaf_count + 1, 0);

  uint32_t offset = 0;
  for (size_t leaf_index = 0; leaf_index < leaf_count; leaf_index++) {
    offsets_[leaf_index] = offset;
    offset += leaves[leaf_index]->pure ? (uint32_t)leaves[leaf_index]->dependencies.size() : 0;
  }

  offsets_[leaf_count] = offset;
  seen_.assign(offset, 0);
}

}  // namespace kodama

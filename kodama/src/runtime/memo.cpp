#include "kodama/runtime/memo.hpp"

namespace kodama {

void LeafMemo::init(const std::vector<std::unique_ptr<Leaf>>& leaves) {
  const size_t n = leaves.size();
  valid_.assign(n, 0);
  status_.assign(n, Status::Idle);
  off_.assign(n + 1, 0);
  uint32_t off = 0;
  for (size_t l = 0; l < n; l++) {
    off_[l] = off;
    off += leaves[l]->pure ? (uint32_t)leaves[l]->deps.size() : 0;
  }
  off_[n] = off;
  seen_.assign(off, 0);
}

}  // namespace kodama

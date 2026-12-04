#pragma once
#include <cstdint>
#include <vector>

namespace kodama {

// 記録された実行中パス。path[0] が根側で、path.back() が次に tick される。
struct Strand {
  std::vector<uint32_t> path;

  // チェックポイント (Reactive*, Timeout) の path 内の位置
  std::vector<uint32_t> checkpoints;

  void clear() {
    path.clear();
    checkpoints.clear();
  }
};

}  // namespace kodama

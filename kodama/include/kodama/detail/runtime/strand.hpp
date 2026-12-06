#pragma once
#include <cstdint>
#include <vector>

namespace kodama {

// 実行中のノードの stack。path[0] が根側で、path.back() が次に tick される。
struct Strand {
  std::vector<uint32_t> path;

  // need_check なノード（Timeout・While）の path 内の位置
  std::vector<uint32_t> checkpoints;

  void clear() {
    path.clear();
    checkpoints.clear();
  }
};

}  // namespace kodama

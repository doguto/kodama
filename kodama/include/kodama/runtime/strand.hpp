#pragma once
#include <cstdint>
#include <vector>

namespace kodama {

// 記録された実行中パス。v[0] が根側で、v.back() が次に tick される。
struct Strand {
  std::vector<uint32_t> v;
  std::vector<uint32_t> seg;  // チェックポイント (Reactive*, Timeout) の v 内の位置
  void clear() {
    v.clear();
    seg.clear();
  }
};

}  // namespace kodama

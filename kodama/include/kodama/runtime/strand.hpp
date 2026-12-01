#pragma once
#include <cstdint>
#include <vector>

namespace kodama {

// A recorded running path. v[0] is the root side, v.back() is ticked next.
struct Strand {
  std::vector<uint32_t> v;
  std::vector<uint32_t> seg;  // positions in v of checkpoints (Reactive*, Timeout)
  void clear() {
    v.clear();
    seg.clear();
  }
};

}  // namespace kodama

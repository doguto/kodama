#pragma once
#include <cassert>
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"

namespace kodama {

// Result cache of pure leaves: a pure leaf is ticked again only when the
// version of one of its input slots changed.
class LeafMemo {
 public:
  void init(const std::vector<std::unique_ptr<Leaf>>& leaves);

  Status eval(uint32_t l, Leaf& L, Ctx& ctx) {
    if (!L.pure) return L.tick(ctx);
    const uint32_t b = off_[l], e = off_[l + 1];
    bool hit = valid_[l];
    for (uint32_t k = b; hit && k < e; k++)
      if (seen_[k] != L.deps[k - b]->version) hit = false;
    if (hit) return status_[l];
    Status s = L.tick(ctx);
    assert(s != Status::Running && "pure leaves must not return Running");
    for (uint32_t k = b; k < e; k++) seen_[k] = L.deps[k - b]->version;
    valid_[l] = 1;
    status_[l] = s;
    return s;
  }

 private:
  std::vector<uint8_t> valid_;
  std::vector<Status> status_;
  std::vector<uint32_t> off_;   // leaf l's versions are seen_[off_[l] .. off_[l+1])
  std::vector<uint32_t> seen_;
};

}  // namespace kodama

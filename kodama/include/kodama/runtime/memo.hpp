#pragma once
#include <cassert>
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"

namespace kodama {

// pure なリーフの結果キャッシュ。入力スロットのバージョンが変わったときだけ再 tick する。
class LeafMemo {
 public:
  void initialize(const std::vector<std::unique_ptr<Leaf>>& leaves);

  Status evaluate(uint32_t leaf_index, Leaf& leaf, Context& context) {
    if (!leaf.pure) return leaf.tick(context);
    const uint32_t begin = offsets_[leaf_index], end = offsets_[leaf_index + 1];
    bool hit = valid_[leaf_index];
    for (uint32_t index = begin; hit && index < end; index++)
      if (seen_[index] != leaf.dependencies[index - begin]->version) hit = false;
    if (hit) return status_[leaf_index];
    Status status = leaf.tick(context);
    assert(status != Status::Running && "pure leaves must not return Running");
    for (uint32_t index = begin; index < end; index++) seen_[index] = leaf.dependencies[index - begin]->version;
    valid_[leaf_index] = 1;
    status_[leaf_index] = status;
    return status;
  }

 private:
  std::vector<uint8_t> valid_;
  std::vector<Status> status_;
  std::vector<uint32_t> offsets_;   // リーフ leaf_index のバージョンは seen_[offsets_[leaf_index] .. offsets_[leaf_index + 1])
  std::vector<uint32_t> seen_;
};

}  // namespace kodama

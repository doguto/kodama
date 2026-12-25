#pragma once
#include <cstddef>
#include <cstdint>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// 実行時に確保する大きさを決める、木の寸法
struct TreeSize {
  size_t node_count = 0;

  // 根から葉までの最長チェーン。どの strand の長さの上限にもなる
  uint32_t max_depth = 0;
};

TreeSize measure(const ir::Node& root);

}  // namespace kodama::builder

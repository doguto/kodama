#pragma once
#include <bt.h>

#include <cstddef>
#include <cstdint>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

// Retry を通るように、1回おきに失敗する
struct Grasp : bt::ActionNode {
  explicit Grasp(std::size_t holding) : holding(holding) {}
  std::size_t holding;
  int64_t attempts = 0;

  bt::Status Update(const bt::Context& context) override {
    if (++attempts % 2 == 1) return bt::Status::FAILURE;
    world_of(context)[holding] = 1;
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine

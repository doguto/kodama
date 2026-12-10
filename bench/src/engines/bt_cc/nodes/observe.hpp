#pragma once
#include <bt.h>

#include <cstddef>

#include "common/alloc_counter.hpp"
#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

// 入力 value を毎 tick 読み、Running を返し続ける
struct Observe : bt::ActionNode {
  explicit Observe(std::size_t value) : value(value) {}
  std::size_t value;

  bt::Status Update(const bt::Context& context) override {
    global_sink = global_sink + world_of(context)[value];
    return bt::Status::RUNNING;
  }
};

}  // namespace bt_cc_engine

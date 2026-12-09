#pragma once
#include <bt.h>

#include <cstddef>
#include <cstdint>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

struct WriteInteger : bt::ActionNode {
  explicit WriteInteger(std::size_t out) : out(out) {}
  std::size_t out;
  int64_t count = 0;

  bt::Status Update(const bt::Context& context) override {
    world_of(context)[out] = ++count;
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine

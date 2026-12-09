#pragma once
#include <bt.h>

#include <cstddef>

#include "common/alloc_counter.hpp"
#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

struct ReadInteger : bt::ActionNode {
  explicit ReadInteger(std::size_t in) : in(in) {}
  std::size_t in;

  bt::Status Update(const bt::Context& context) override {
    global_sink += world_of(context)[in];
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine

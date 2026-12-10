#pragma once
#include <bt.h>

#include <cstddef>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

// kodama・BT.CPP の Script "x += 1" に当たる. bt.cc にはスクリプトがないので C++ で書く
struct Increment : bt::ActionNode {
  explicit Increment(std::size_t value) : value(value) {}
  std::size_t value;

  bt::Status Update(const bt::Context& context) override {
    world_of(context)[value] += 1;
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine

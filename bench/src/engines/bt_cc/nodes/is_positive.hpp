#pragma once
#include <bt.h>

#include <cstddef>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

struct IsPositive : bt::ConditionNode {
  explicit IsPositive(std::size_t value) : value(value) {}
  std::size_t value;

  bool Check(const bt::Context& context) override { return world_of(context)[value] > 0; }
};

}  // namespace bt_cc_engine

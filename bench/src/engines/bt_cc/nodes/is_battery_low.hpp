#pragma once
#include <bt.h>

#include <cstddef>
#include <cstdint>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

struct IsBatteryLow : bt::ConditionNode {
  IsBatteryLow(std::size_t battery, int64_t threshold) : battery(battery), threshold(threshold) {}
  std::size_t battery;
  int64_t threshold;

  bool Check(const bt::Context& context) override { return world_of(context)[battery] < threshold; }
};

}  // namespace bt_cc_engine

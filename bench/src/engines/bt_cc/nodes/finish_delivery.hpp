#pragma once
#include <bt.h>

#include <cstddef>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

// kodama・BT.CPP の Script "holding = 0; delivered += 1" に当たる
struct FinishDelivery : bt::ActionNode {
  FinishDelivery(std::size_t holding, std::size_t delivered) : holding(holding), delivered(delivered) {}
  std::size_t holding;
  std::size_t delivered;

  bt::Status Update(const bt::Context& context) override {
    World& world = world_of(context);
    world[holding] = 0;
    world[delivered] += 1;
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine

#pragma once
#include <bt.h>

#include <cstddef>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

struct WaitForItem : bt::ActionNode {
  explicit WaitForItem(std::size_t visible) : visible(visible) {}
  std::size_t visible;

  bt::Status Update(const bt::Context& context) override {
    return world_of(context)[visible] > 0 ? bt::Status::SUCCESS : bt::Status::RUNNING;
  }
};

}  // namespace bt_cc_engine

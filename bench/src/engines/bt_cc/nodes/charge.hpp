#pragma once
#include <bt.h>

#include <cstddef>
#include <cstdint>

#include "engines/bt_cc/nodes/world_access.hpp"

namespace bt_cc_engine {

// battery が target になるまで charging を立てる. 電池を増やすのはベンチマーク側
struct Charge : bt::ActionNode {
  Charge(std::size_t battery, int64_t target, std::size_t charging) : battery(battery), target(target), charging(charging) {}
  std::size_t battery;
  int64_t target;
  std::size_t charging;

  bt::Status Update(const bt::Context& context) override {
    World& world = world_of(context);
    const bool done = world[battery] >= target;
    world[charging] = done ? 0 : 1;
    return done ? bt::Status::SUCCESS : bt::Status::RUNNING;
  }
};

}  // namespace bt_cc_engine

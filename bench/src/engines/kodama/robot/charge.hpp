#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

#include "scenarios/robot.hpp"

using namespace kodama;

namespace kodama_engine::robot {

// 充電を始め、電池が target になるまで待つ
struct Charge : Action {
  explicit Charge(scenario::Robot& robot) : robot(robot) {}

  scenario::Robot& robot;
  In<int64_t> battery{this, "battery"};
  In<int64_t> target{this, "target"};

  void on_start() override { robot.set_charging(true); }

  Status on_tick() override {
    if (*battery < *target) return Status::Running;
    robot.set_charging(false);
    return Status::Success;
  }

  void on_halt() override { robot.set_charging(false); }
};

}  // namespace kodama_engine::robot

#pragma once
#include <bt.h>

#include <cstdint>

#include "scenarios/robot.hpp"

namespace bt_cc_engine::robot {

// 充電を始め、電池が target になるまで待つ. 中断されたら、次に走り出したときに充電が止まる
struct Charge : bt::ActionNode {
  Charge(scenario::Robot* robot, const int64_t* battery, int64_t target) : robot(*robot), battery(*battery), target(target) {}
  scenario::Robot& robot;
  const int64_t& battery;
  int64_t target;

  bt::Status Update(const bt::Context&) override {
    if (battery < target) {
      robot.set_charging(true);
      return bt::Status::RUNNING;
    }
    robot.set_charging(false);
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine::robot

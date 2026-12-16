#pragma once
#include <bt.h>

#include "scenarios/robot.hpp"

namespace bt_cc_engine::robot {

// グリッパーのサービスを呼んで、今いる場所の物をつかむ
struct Grasp : bt::ActionNode {
  explicit Grasp(scenario::Robot* robot) : robot(*robot) {}
  scenario::Robot& robot;

  bt::Status Update(const bt::Context&) override { return robot.grasp() ? bt::Status::SUCCESS : bt::Status::FAILURE; }
};

// つかんでいる物を置く
struct Release : bt::ActionNode {
  explicit Release(scenario::Robot* robot) : robot(*robot) {}
  scenario::Robot& robot;

  bt::Status Update(const bt::Context&) override {
    robot.release();
    return bt::Status::SUCCESS;
  }
};

// 発射機に込めた玉を撃つ
struct Shoot : bt::ActionNode {
  explicit Shoot(scenario::Robot* robot) : robot(*robot) {}
  scenario::Robot& robot;

  bt::Status Update(const bt::Context&) override {
    robot.shoot();
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine::robot

#pragma once
#include <BrainTree.h>

#include "scenarios/robot.hpp"

namespace brain_tree_engine::robot {

// グリッパーのサービスを呼んで、今いる場所の物をつかむ
struct Grasp : BrainTree::Leaf {
  explicit Grasp(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;

  Status update() override { return robot.grasp() ? Status::Success : Status::Failure; }
};

// つかんでいる物を置く
struct Release : BrainTree::Leaf {
  explicit Release(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;

  Status update() override {
    robot.release();
    return Status::Success;
  }
};

// 発射機に込めた玉を撃つ
struct Shoot : BrainTree::Leaf {
  explicit Shoot(scenario::Robot& robot) : robot(robot) {}
  scenario::Robot& robot;

  Status update() override {
    robot.shoot();
    return Status::Success;
  }
};

}  // namespace brain_tree_engine::robot

#pragma once
#include <BrainTree.h>

#include <utility>

#include "scenarios/robot.hpp"

namespace brain_tree_engine::robot {

// 充電を始め、電池が target になるまで待つ. 中断されたら、次に走り出したときに充電が止まる
struct Charge : BrainTree::Leaf {
  Charge(BrainTree::Blackboard::Ptr blackboard, scenario::Robot& robot, int target) : Leaf(std::move(blackboard)), robot(robot), target(target) {}
  scenario::Robot& robot;
  int target;

  Status update() override {
    if (blackboard->getInt("battery") < target) {
      robot.set_charging(true);
      return Status::Running;
    }
    robot.set_charging(false);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine::robot

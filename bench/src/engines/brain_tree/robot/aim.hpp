#pragma once
#include <cstdint>
#include <string>

#include "engines/brain_tree/robot/robot_action.hpp"

namespace brain_tree_engine::robot {

// 発射機を、ブラックボードの target の的へ向ける
struct Aim : RobotAction {
  using RobotAction::RobotAction;

  uint64_t send_goal() override { return robot.aim(blackboard->getInt("target")); }
  scenario::GoalStatus status_of(uint64_t id) override { return robot.arm(id); }
};

// アームを決まった姿勢にする
struct MoveArm : RobotAction {
  MoveArm(BrainTree::Blackboard::Ptr blackboard, scenario::Robot& robot, const uint64_t* tick, std::string pose)
      : RobotAction(std::move(blackboard), robot, tick), pose(std::move(pose)) {}
  std::string pose;

  uint64_t send_goal() override { return robot.move_arm(pose); }
  scenario::GoalStatus status_of(uint64_t id) override { return robot.arm(id); }
};

}  // namespace brain_tree_engine::robot

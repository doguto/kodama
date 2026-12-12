#pragma once
#include <cstdint>
#include <string>

#include "engines/bt_cc/robot/robot_action.hpp"

namespace bt_cc_engine::robot {

// 発射機を的へ向ける
struct Aim : RobotAction {
  Aim(scenario::Robot* robot, const int64_t* target) : RobotAction(robot), target(*target) {}
  const int64_t& target;

  uint64_t send_goal() override { return robot.aim(target); }
  scenario::GoalStatus status(uint64_t id) override { return robot.arm(id); }
};

// アームを決まった姿勢にする
struct MoveArm : RobotAction {
  MoveArm(scenario::Robot* robot, std::string pose) : RobotAction(robot), pose(std::move(pose)) {}
  std::string pose;

  uint64_t send_goal() override { return robot.move_arm(pose); }
  scenario::GoalStatus status(uint64_t id) override { return robot.arm(id); }
};

}  // namespace bt_cc_engine::robot

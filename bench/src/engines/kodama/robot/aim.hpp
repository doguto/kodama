#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

using namespace kodama;

namespace kodama_engine::robot {

// 発射機を的へ向けるアクションクライアント
struct Aim : Action {
  explicit Aim(scenario::Robot& robot) : robot(robot) {}

  scenario::Robot& robot;
  In<int64_t> target{this, "target"};
  uint64_t handle = 0;

  void on_start() override { handle = robot.aim(*target); }

  Status on_tick() override {
    switch (robot.arm(handle)) {
      case scenario::GoalStatus::Running: return Status::Running;
      case scenario::GoalStatus::Succeeded: return Status::Success;
      default: return Status::Failure;
    }
  }

  void on_halt() override { robot.cancel_arm(handle); }
};

// アームを決まった姿勢にするアクションクライアント
struct MoveArm : Action {
  explicit MoveArm(scenario::Robot& robot) : robot(robot) {}

  scenario::Robot& robot;
  In<std::string> pose{this, "pose"};
  uint64_t handle = 0;

  void on_start() override { handle = robot.move_arm(*pose); }

  Status on_tick() override {
    switch (robot.arm(handle)) {
      case scenario::GoalStatus::Running: return Status::Running;
      case scenario::GoalStatus::Succeeded: return Status::Success;
      default: return Status::Failure;
    }
  }

  void on_halt() override { robot.cancel_arm(handle); }
};

}  // namespace kodama_engine::robot

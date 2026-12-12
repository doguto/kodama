#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

using namespace kodama;

namespace kodama_engine::robot {

// Nav2 の NavigateToPose のアクションクライアントに当たる. 入ったときにゴールを送り、結果を待つ. 中断されたらキャンセルする
struct NavigateTo : Action {
  explicit NavigateTo(scenario::Robot& robot) : robot(robot) {}

  scenario::Robot& robot;
  In<std::string> goal{this, "goal"};
  uint64_t handle = 0;

  void on_start() override { handle = robot.navigate(*goal); }

  Status on_tick() override {
    switch (robot.navigation(handle)) {
      case scenario::GoalStatus::Running: return Status::Running;
      case scenario::GoalStatus::Succeeded: return Status::Success;
      default: return Status::Failure;
    }
  }

  void on_halt() override { robot.cancel_navigation(handle); }
};

// ライン追従のコントローラに当たる. 移動先までラインに沿って走る
struct LineTrace : NavigateTo {
  using NavigateTo::NavigateTo;
};

}  // namespace kodama_engine::robot

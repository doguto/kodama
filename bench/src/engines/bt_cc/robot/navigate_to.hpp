#pragma once
#include <cstdint>
#include <string>

#include "engines/bt_cc/robot/robot_action.hpp"

namespace bt_cc_engine::robot {

// Nav2 の NavigateToPose に当たるアクションクライアント
struct NavigateTo : RobotAction {
  NavigateTo(scenario::Robot* robot, std::string goal) : RobotAction(robot), goal(std::move(goal)) {}
  std::string goal;

  uint64_t send_goal() override { return robot.navigate(goal); }
  scenario::GoalStatus status(uint64_t id) override { return robot.navigation(id); }
};

// ライン追従のコントローラに当たる. 移動先までラインに沿って走る
struct LineTrace : NavigateTo {
  using NavigateTo::NavigateTo;
};

}  // namespace bt_cc_engine::robot

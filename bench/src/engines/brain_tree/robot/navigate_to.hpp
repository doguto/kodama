#pragma once
#include <cstdint>
#include <string>

#include "engines/brain_tree/robot/robot_action.hpp"

namespace brain_tree_engine::robot {

// Nav2 の NavigateToPose に当たるアクションクライアント
struct NavigateTo : RobotAction {
  NavigateTo(BrainTree::Blackboard::Ptr blackboard, scenario::Robot& robot, const uint64_t* tick, std::string goal)
      : RobotAction(std::move(blackboard), robot, tick), goal(std::move(goal)) {}
  std::string goal;

  uint64_t send_goal() override { return robot.navigate(goal); }
  scenario::GoalStatus status_of(uint64_t id) override { return robot.navigation(id); }
};

// ライン追従のコントローラに当たる. 移動先までラインに沿って走る
struct LineTrace : NavigateTo {
  using NavigateTo::NavigateTo;
};

}  // namespace brain_tree_engine::robot

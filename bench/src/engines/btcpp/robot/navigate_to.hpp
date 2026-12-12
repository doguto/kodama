#pragma once
#include <behaviortree_cpp/action_node.h>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

namespace btcpp_engine::robot {

inline BT::NodeStatus status_of(scenario::GoalStatus status) {
  switch (status) {
    case scenario::GoalStatus::Running: return BT::NodeStatus::RUNNING;
    case scenario::GoalStatus::Succeeded: return BT::NodeStatus::SUCCESS;
    default: return BT::NodeStatus::FAILURE;
  }
}

// Nav2 の NavigateToPose のアクションクライアントに当たる. 入ったときにゴールを送り、結果を待つ. 中断されたらキャンセルする
struct NavigateTo : BT::StatefulActionNode {
  NavigateTo(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot)
      : StatefulActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return { BT::InputPort<std::string>("goal") }; }

  scenario::Robot& robot;
  uint64_t handle = 0;

  BT::NodeStatus onStart() override {
    handle = robot.navigate(getInput<std::string>("goal").value());
    return BT::NodeStatus::RUNNING;
  }
  BT::NodeStatus onRunning() override { return status_of(robot.navigation(handle)); }
  void onHalted() override { robot.cancel_navigation(handle); }
};

// ライン追従のコントローラに当たる. 移動先までラインに沿って走る
struct LineTrace : NavigateTo {
  using NavigateTo::NavigateTo;
};

}  // namespace btcpp_engine::robot

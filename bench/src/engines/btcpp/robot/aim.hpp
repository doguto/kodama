#pragma once
#include <behaviortree_cpp/action_node.h>

#include <cstdint>
#include <string>

#include "engines/btcpp/robot/navigate_to.hpp"
#include "scenarios/robot.hpp"

namespace btcpp_engine::robot {

// 発射機を的へ向けるアクションクライアント
struct Aim : BT::StatefulActionNode {
  Aim(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : StatefulActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("target") }; }

  scenario::Robot& robot;
  uint64_t handle = 0;

  BT::NodeStatus onStart() override {
    handle = robot.aim(getInput<int64_t>("target").value());
    return BT::NodeStatus::RUNNING;
  }
  BT::NodeStatus onRunning() override { return status_of(robot.arm(handle)); }
  void onHalted() override { robot.cancel_arm(handle); }
};

// アームを決まった姿勢にするアクションクライアント
struct MoveArm : BT::StatefulActionNode {
  MoveArm(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : StatefulActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return { BT::InputPort<std::string>("pose") }; }

  scenario::Robot& robot;
  uint64_t handle = 0;

  BT::NodeStatus onStart() override {
    handle = robot.move_arm(getInput<std::string>("pose").value());
    return BT::NodeStatus::RUNNING;
  }
  BT::NodeStatus onRunning() override { return status_of(robot.arm(handle)); }
  void onHalted() override { robot.cancel_arm(handle); }
};

}  // namespace btcpp_engine::robot

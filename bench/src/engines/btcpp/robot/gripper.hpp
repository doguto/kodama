#pragma once
#include <behaviortree_cpp/action_node.h>

#include <string>

#include "scenarios/robot.hpp"

namespace btcpp_engine::robot {

// グリッパーのサービスを呼んで、今いる場所の物をつかむ
struct Grasp : BT::SyncActionNode {
  Grasp(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : SyncActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return {}; }
  scenario::Robot& robot;

  BT::NodeStatus tick() override { return robot.grasp() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE; }
};

// つかんでいる物を置く
struct Release : BT::SyncActionNode {
  Release(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : SyncActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return {}; }
  scenario::Robot& robot;

  BT::NodeStatus tick() override {
    robot.release();
    return BT::NodeStatus::SUCCESS;
  }
};

// 発射機に込めた玉を撃つ
struct Shoot : BT::SyncActionNode {
  Shoot(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : SyncActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return {}; }
  scenario::Robot& robot;

  BT::NodeStatus tick() override {
    robot.shoot();
    return BT::NodeStatus::SUCCESS;
  }
};

}  // namespace btcpp_engine::robot

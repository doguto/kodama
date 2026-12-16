#pragma once
#include <behaviortree_cpp/action_node.h>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

namespace btcpp_engine::robot {

// 充電を始め、電池が target になるまで待つ
struct Charge : BT::StatefulActionNode {
  Charge(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : StatefulActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("battery"), BT::InputPort<int64_t>("target") }; }

  scenario::Robot& robot;

  BT::NodeStatus onStart() override {
    robot.set_charging(true);
    return onRunning();
  }
  BT::NodeStatus onRunning() override {
    if (getInput<int64_t>("battery").value() < getInput<int64_t>("target").value()) return BT::NodeStatus::RUNNING;
    robot.set_charging(false);
    return BT::NodeStatus::SUCCESS;
  }
  void onHalted() override { robot.set_charging(false); }
};

}  // namespace btcpp_engine::robot

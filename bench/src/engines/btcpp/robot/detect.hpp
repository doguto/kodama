#pragma once
#include <behaviortree_cpp/action_node.h>

#include <cstdint>
#include <string>

#include "scenarios/robot.hpp"

namespace btcpp_engine::robot {

// カメラの認識サービスを呼び、光っている的を返す
struct DetectTarget : BT::SyncActionNode {
  DetectTarget(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : SyncActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return { BT::OutputPort<int64_t>("target") }; }
  scenario::Robot& robot;

  BT::NodeStatus tick() override {
    setOutput<int64_t>("target", robot.detect_target());
    return BT::NodeStatus::SUCCESS;
  }
};

// つかんでいるブロックの色を返す
struct DetectColor : BT::SyncActionNode {
  DetectColor(const std::string& name, const BT::NodeConfig& config, scenario::Robot& robot) : SyncActionNode(name, config), robot(robot) {}
  static BT::PortsList providedPorts() { return { BT::OutputPort<std::string>("color") }; }
  scenario::Robot& robot;

  BT::NodeStatus tick() override {
    setOutput("color", robot.detect_color());
    return BT::NodeStatus::SUCCESS;
  }
};

}  // namespace btcpp_engine::robot

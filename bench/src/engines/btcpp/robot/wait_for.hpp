#pragma once
#include <behaviortree_cpp/action_node.h>

#include <string>

namespace btcpp_engine::robot {

// センサの値が value（既定は true）になるまで待つ
struct WaitFor : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<bool>("signal"), BT::InputPort<bool>("value", true, "") }; }

  BT::NodeStatus onStart() override { return onRunning(); }
  BT::NodeStatus onRunning() override {
    return getInput<bool>("signal").value() == getInput<bool>("value").value() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }
  void onHalted() override {}
};

}  // namespace btcpp_engine::robot

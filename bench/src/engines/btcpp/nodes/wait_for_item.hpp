#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

namespace btcpp_engine {

struct WaitForItem : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("visible") }; }

  BT::NodeStatus onStart() override { return onRunning(); }

  BT::NodeStatus onRunning() override {
    return getInput<int64_t>("visible").value() > 0 ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }

  void onHalted() override {}
};

}  // namespace btcpp_engine

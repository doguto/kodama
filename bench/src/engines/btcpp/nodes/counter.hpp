#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

namespace btcpp_engine {

struct Counter : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("limit") }; }

  int64_t count = 0;

  BT::NodeStatus onStart() override {
    count = 0;
    return onRunning();
  }

  BT::NodeStatus onRunning() override {
    count++;
    return count >= getInput<int64_t>("limit").value() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }

  void onHalted() override {}
};

}  // namespace btcpp_engine

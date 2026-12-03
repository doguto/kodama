#pragma once
#include <behaviortree_cpp/action_node.h>

namespace btcpp_engine {

struct Running : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return {}; }

  BT::NodeStatus onStart() override { return BT::NodeStatus::RUNNING; }
  BT::NodeStatus onRunning() override { return BT::NodeStatus::RUNNING; }
  void onHalted() override {}
};

}  // namespace btcpp_engine

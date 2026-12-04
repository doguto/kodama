#pragma once
#include <behaviortree_cpp/basic_types.h>
#include <behaviortree_cpp/condition_node.h>

namespace btcpp_engine {

struct Alternate : BT::ConditionNode {
  using ConditionNode::ConditionNode;
  static BT::PortsList providedPorts() { return {}; }

  bool succeeded = false;

  BT::NodeStatus tick() override {
    succeeded = !succeeded;
    return succeeded ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  }
};

}  // namespace btcpp_engine

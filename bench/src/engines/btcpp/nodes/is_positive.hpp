#pragma once
#include <behaviortree_cpp/basic_types.h>
#include <behaviortree_cpp/condition_node.h>

#include <cstdint>

namespace btcpp_engine {

struct IsPositive : BT::ConditionNode {
  using ConditionNode::ConditionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("x") }; }

  BT::NodeStatus tick() override {
    return getInput<int64_t>("x").value() > 0 ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  }
};

}  // namespace btcpp_engine

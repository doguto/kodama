#pragma once
#include <behaviortree_cpp/basic_types.h>
#include <behaviortree_cpp/condition_node.h>

#include <cstdint>

namespace btcpp_engine {

struct IsBatteryLow : BT::ConditionNode {
  using ConditionNode::ConditionNode;
  static BT::PortsList providedPorts() {
    return { BT::InputPort<int64_t>("battery"), BT::InputPort<int64_t>("threshold") };
  }

  BT::NodeStatus tick() override {
    return getInput<int64_t>("battery").value() < getInput<int64_t>("threshold").value() ? BT::NodeStatus::SUCCESS
                                                                                          : BT::NodeStatus::FAILURE;
  }
};

}  // namespace btcpp_engine

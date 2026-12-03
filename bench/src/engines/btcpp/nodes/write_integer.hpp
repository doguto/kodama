#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

namespace btcpp_engine {

struct WriteInteger : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static BT::PortsList providedPorts() { return { BT::OutputPort<int64_t>("out") }; }

  int64_t count = 0;

  BT::NodeStatus tick() override {
    setOutput("out", ++count);
    return BT::NodeStatus::SUCCESS;
  }
};

}  // namespace btcpp_engine

#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

namespace btcpp_engine {

// Retry を通るように、1回おきに失敗する
struct Grasp : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static BT::PortsList providedPorts() { return { BT::OutputPort<int64_t>("holding") }; }

  int64_t attempts = 0;

  BT::NodeStatus tick() override {
    if (++attempts % 2 == 1) return BT::NodeStatus::FAILURE;
    setOutput<int64_t>("holding", 1);
    return BT::NodeStatus::SUCCESS;
  }
};

}  // namespace btcpp_engine

#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

#include "common/alloc_counter.hpp"

namespace btcpp_engine {

struct ReadInteger : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("in") }; }

  BT::NodeStatus tick() override {
    global_sink += getInput<int64_t>("in").value();
    return BT::NodeStatus::SUCCESS;
  }
};

}  // namespace btcpp_engine

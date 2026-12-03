#pragma once
#include <behaviortree_cpp/action_node.h>

#include "common/alloc_counter.hpp"

namespace btcpp_engine {

struct Noop : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static BT::PortsList providedPorts() { return {}; }

  BT::NodeStatus tick() override {
    global_sink = global_sink + 1;
    return BT::NodeStatus::SUCCESS;
  }
};

}  // namespace btcpp_engine

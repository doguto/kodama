#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

#include "common/alloc_counter.hpp"

namespace btcpp_engine {

// 入力 value を毎 tick 読み、Running を返し続ける
struct Observe : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("value") }; }

  BT::NodeStatus onStart() override { return onRunning(); }
  BT::NodeStatus onRunning() override {
    global_sink = global_sink + getInput<int64_t>("value").value();
    return BT::NodeStatus::RUNNING;
  }
  void onHalted() override {}
};

}  // namespace btcpp_engine

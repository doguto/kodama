#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>

namespace btcpp_engine {

// battery が target になるまで charging を立てる。電池を増やすのはベンチマーク側
struct Charge : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() {
    return { BT::InputPort<int64_t>("battery"), BT::InputPort<int64_t>("target"), BT::OutputPort<int64_t>("charging") };
  }

  BT::NodeStatus onStart() override { return onRunning(); }

  BT::NodeStatus onRunning() override {
    const bool done = getInput<int64_t>("battery").value() >= getInput<int64_t>("target").value();
    setOutput<int64_t>("charging", done ? 0 : 1);
    return done ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }

  void onHalted() override { setOutput<int64_t>("charging", 0); }
};

}  // namespace btcpp_engine

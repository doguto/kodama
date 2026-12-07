#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>

#include <cstdint>
#include <string>

namespace btcpp_engine {

// goal へ ticks tick かけて移動する
struct MoveTo : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() {
    return { BT::InputPort<std::string>("goal"), BT::InputPort<int64_t>("ticks") };
  }

  std::string target;
  int64_t elapsed = 0;

  BT::NodeStatus onStart() override {
    target = getInput<std::string>("goal").value();
    elapsed = 0;
    return onRunning();
  }

  BT::NodeStatus onRunning() override {
    return ++elapsed >= getInput<int64_t>("ticks").value() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }

  void onHalted() override {}
};

}  // namespace btcpp_engine

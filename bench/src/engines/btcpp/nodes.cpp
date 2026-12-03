#include "engines/btcpp/nodes.hpp"

#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>
#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/condition_node.h>

#include "common/alloc_counter.hpp"

namespace btcpp_engine {
namespace {

using BT::NodeStatus;
using BT::PortsList;

struct Noop : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static PortsList providedPorts() { return {}; }
  NodeStatus tick() override {
    global_sink = global_sink + 1;
    return NodeStatus::SUCCESS;
  }
};

struct Running : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static PortsList providedPorts() { return {}; }
  NodeStatus onStart() override { return NodeStatus::RUNNING; }
  NodeStatus onRunning() override { return NodeStatus::RUNNING; }
  void onHalted() override {}
};

struct IsPositive : BT::ConditionNode {
  using ConditionNode::ConditionNode;
  static PortsList providedPorts() { return { BT::InputPort<int>("x") }; }
  NodeStatus tick() override { return getInput<int>("x").value() > 0 ? NodeStatus::SUCCESS : NodeStatus::FAILURE; }
};

struct ReadInteger : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static PortsList providedPorts() { return { BT::InputPort<int>("in") }; }
  NodeStatus tick() override {
    global_sink += getInput<int>("in").value();
    return NodeStatus::SUCCESS;
  }
};

}  // namespace

BT::BehaviorTreeFactory& factory() {
  static BT::BehaviorTreeFactory factory_instance;
  static const bool registered = [] {
    factory_instance.registerNodeType<Noop>("Noop");
    factory_instance.registerNodeType<Running>("Running");
    factory_instance.registerNodeType<IsPositive>("IsPositive");
    // BT.CPP には純粋性の区別がないので、同じノードを別名で登録する
    factory_instance.registerNodeType<IsPositive>("IsPositiveImpure");
    factory_instance.registerNodeType<ReadInteger>("ReadInteger");
    return true;
  }();
  (void)registered;
  return factory_instance;
}

}  // namespace btcpp_engine

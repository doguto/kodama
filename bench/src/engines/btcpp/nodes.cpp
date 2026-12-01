#include "engines/btcpp/nodes.hpp"

#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>
#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/condition_node.h>

#include "common/alloc_counter.hpp"

namespace bt {
namespace {

using BT::NodeStatus;
using BT::PortsList;

struct Noop : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static PortsList providedPorts() { return {}; }
  NodeStatus tick() override {
    g_sink = g_sink + 1;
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

struct ReadInt : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static PortsList providedPorts() { return { BT::InputPort<int>("in") }; }
  NodeStatus tick() override {
    g_sink += getInput<int>("in").value();
    return NodeStatus::SUCCESS;
  }
};

}  // namespace

BT::BehaviorTreeFactory& factory() {
  static BT::BehaviorTreeFactory f;
  static const bool registered = [] {
    f.registerNodeType<Noop>("Noop");
    f.registerNodeType<Running>("Running");
    f.registerNodeType<IsPositive>("IsPositive");
    // BT.CPP には純粋性の区別がないので、同じノードを別名で登録する
    f.registerNodeType<IsPositive>("IsPositiveImpure");
    f.registerNodeType<ReadInt>("ReadInt");
    return true;
  }();
  (void)registered;
  return f;
}

}  // namespace bt

#pragma once
#include <behaviortree_cpp/action_node.h>
#include <behaviortree_cpp/basic_types.h>
#include <behaviortree_cpp/condition_node.h>

#include <cstdint>
#include <functional>

// 独自ロボコン（trees/btcpp/scenarios/）の葉. 代入は BT.CPP の Script で書くので、ここにはない
namespace btcpp_engine::contest {

// a と b を比べる条件. Compare は std::equal_to などの比較
template <class Compare>
struct Comparison : BT::ConditionNode {
  using ConditionNode::ConditionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("a"), BT::InputPort<int64_t>("b") }; }

  BT::NodeStatus tick() override {
    const bool result = Compare{}(getInput<int64_t>("a").value(), getInput<int64_t>("b").value());
    return result ? BT::NodeStatus::SUCCESS : BT::NodeStatus::FAILURE;
  }
};

// ticks tick かけて終わる動作. hold が 0 でない間は進まない
struct Work : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("ticks"), BT::InputPort<int64_t>("hold") }; }

  int64_t elapsed = 0;

  BT::NodeStatus onStart() override {
    elapsed = 0;
    return onRunning();
  }

  BT::NodeStatus onRunning() override {
    if (getInput<int64_t>("hold").value() != 0) return BT::NodeStatus::RUNNING;
    return ++elapsed >= getInput<int64_t>("ticks").value() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }

  void onHalted() override {}
};

// flag が正になるまで待つ. budget tick 待っても来なければ失敗
struct WaitFor : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("flag"), BT::InputPort<int64_t>("budget") }; }

  int64_t waited = 0;

  BT::NodeStatus onStart() override {
    waited = 0;
    return onRunning();
  }

  BT::NodeStatus onRunning() override {
    if (getInput<int64_t>("flag").value() > 0) return BT::NodeStatus::SUCCESS;
    return ++waited >= getInput<int64_t>("budget").value() ? BT::NodeStatus::FAILURE : BT::NodeStatus::RUNNING;
  }

  void onHalted() override {}
};

// ticks tick かけて試し、1回おきに失敗する
struct Try : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::InputPort<int64_t>("ticks") }; }

  int64_t elapsed = 0;
  int64_t attempts = 0;

  BT::NodeStatus onStart() override {
    elapsed = 0;
    return onRunning();
  }

  BT::NodeStatus onRunning() override {
    if (++elapsed < getInput<int64_t>("ticks").value()) return BT::NodeStatus::RUNNING;
    return ++attempts % 2 == 1 ? BT::NodeStatus::FAILURE : BT::NodeStatus::SUCCESS;
  }

  void onHalted() override {}
};

// level を 1 tick に 1 ずつ上げ、target に届いたら終わる
struct ChargeTo : BT::StatefulActionNode {
  using StatefulActionNode::StatefulActionNode;
  static BT::PortsList providedPorts() { return { BT::BidirectionalPort<int64_t>("level"), BT::InputPort<int64_t>("target") }; }

  BT::NodeStatus onStart() override { return onRunning(); }

  BT::NodeStatus onRunning() override {
    const int64_t level = getInput<int64_t>("level").value() + 1;
    setOutput<int64_t>("level", level);
    return level >= getInput<int64_t>("target").value() ? BT::NodeStatus::SUCCESS : BT::NodeStatus::RUNNING;
  }

  void onHalted() override {}
};

// すぐ終わる計算. out = (a * 7 + b) % mod
struct Compute : BT::SyncActionNode {
  using SyncActionNode::SyncActionNode;
  static BT::PortsList providedPorts() {
    return { BT::InputPort<int64_t>("a"), BT::InputPort<int64_t>("b"), BT::InputPort<int64_t>("mod"), BT::OutputPort<int64_t>("out") };
  }

  BT::NodeStatus tick() override {
    const int64_t a = getInput<int64_t>("a").value();
    const int64_t b = getInput<int64_t>("b").value();
    setOutput<int64_t>("out", (a * 7 + b) % getInput<int64_t>("mod").value());
    return BT::NodeStatus::SUCCESS;
  }
};

inline void register_nodes(BT::BehaviorTreeFactory& factory) {
  factory.registerNodeType<Comparison<std::equal_to<int64_t>>>("Eq");
  factory.registerNodeType<Comparison<std::not_equal_to<int64_t>>>("Ne");
  factory.registerNodeType<Comparison<std::less<int64_t>>>("Lt");
  factory.registerNodeType<Comparison<std::less_equal<int64_t>>>("Le");
  factory.registerNodeType<Comparison<std::greater<int64_t>>>("Gt");
  factory.registerNodeType<Comparison<std::greater_equal<int64_t>>>("Ge");
  factory.registerNodeType<Work>("Work");
  factory.registerNodeType<WaitFor>("WaitFor");
  factory.registerNodeType<Try>("Try");
  factory.registerNodeType<ChargeTo>("ChargeTo");
  factory.registerNodeType<Compute>("Compute");
}

}  // namespace btcpp_engine::contest

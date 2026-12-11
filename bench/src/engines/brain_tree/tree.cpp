#include "engines/brain_tree/tree.hpp"

#include <functional>
#include <memory>
#include <string>

#include "engines/brain_tree/nodes/charge.hpp"
#include "engines/brain_tree/nodes/contest.hpp"
#include "engines/brain_tree/nodes/counter.hpp"
#include "engines/brain_tree/nodes/finish_delivery.hpp"
#include "engines/brain_tree/nodes/grasp.hpp"
#include "engines/brain_tree/nodes/increment.hpp"
#include "engines/brain_tree/nodes/is_battery_low.hpp"
#include "engines/brain_tree/nodes/is_positive.hpp"
#include "engines/brain_tree/nodes/move_to.hpp"
#include "engines/brain_tree/nodes/noop.hpp"
#include "engines/brain_tree/nodes/reactive_selector.hpp"
#include "engines/brain_tree/nodes/reactive_sequence.hpp"
#include "engines/brain_tree/nodes/restart_after_interruption.hpp"
#include "engines/brain_tree/nodes/retry.hpp"
#include "engines/brain_tree/nodes/running.hpp"
#include "engines/brain_tree/nodes/timeout.hpp"
#include "engines/brain_tree/nodes/wait_for_item.hpp"

namespace brain_tree_engine {
namespace {

template <class Composite, class... Arguments>
std::shared_ptr<Composite> composite(std::initializer_list<BrainTree::Node::Ptr> children, Arguments... arguments) {
  auto node = std::make_shared<Composite>(arguments...);
  for (const auto& child : children) node->addChild(child);
  return node;
}

// 中断されうる Sequence・Selector
using Sequence = RestartAfterInterruption<BrainTree::Sequence>;
using Selector = RestartAfterInterruption<BrainTree::Selector>;

template <class Decorator>
std::shared_ptr<Decorator> decorate(std::shared_ptr<Decorator> node, BrainTree::Node::Ptr child) {
  node->setChild(std::move(child));
  return node;
}

}  // namespace

// BrainTree の Sequence・Selector は Running の子から再開する（BT.CPP の Sequence・Fallback に当たる）
bool Tree::build(const std::string& group, const std::string& label, int size) {
  BrainTree::Node::Ptr root;

  if (group == "leaf") {
    root = std::make_shared<Noop>();
  } else if (group == "wide") {
    auto sequence = std::make_shared<BrainTree::Sequence>();
    for (int index = 0; index < size; index++) sequence->addChild(std::make_shared<Noop>());
    root = sequence;
  } else if (group == "depth" && label == "Sequence") {
    root = std::make_shared<Running>();
    for (int depth = 0; depth < size; depth++) root = composite<BrainTree::Sequence>({ root });
  } else if (group == "depth" && label == "Check") {
    root = std::make_shared<Running>();
    for (int depth = 0; depth < size; depth++)
      root = composite<ReactiveSequence>({ std::make_shared<IsPositive>(blackboard_, "x"), root });
  } else if (group == "script") {
    auto sequence = std::make_shared<BrainTree::Sequence>();
    for (int index = 0; index < size; index++) sequence->addChild(std::make_shared<Increment>(blackboard_, "x"));
    root = sequence;
  } else if (group == "delivery") {
    auto pick_up = composite<Sequence>(
        {
            std::make_shared<MoveTo>("conveyor", 40, &tick_),
            decorate(std::make_shared<Timeout>(3000, &tick_), std::make_shared<WaitForItem>(blackboard_)),
            decorate(std::make_shared<Retry>(3, &tick_), std::make_shared<Grasp>(blackboard_)),
        },
        &tick_);
    auto recharge = composite<BrainTree::Sequence>({
        std::make_shared<MoveTo>("dock", 30, &tick_),
        std::make_shared<Charge>(blackboard_, 90),
    });
    auto deliver = composite<Sequence>(
        {
            // 運んでいる途中で充電に割り込まれたら、拾い直さない
            composite<Selector>({ std::make_shared<IsPositive>(blackboard_, "holding"), pick_up }, &tick_),
            std::make_shared<MoveTo>("shelf", 40, &tick_),
            std::make_shared<FinishDelivery>(blackboard_),
        },
        &tick_);
    root = composite<BrainTree::Selector>({
        composite<ReactiveSequence>({
            decorate(std::make_shared<BrainTree::Inverter>(), std::make_shared<IsBatteryLow>(blackboard_, 30)),
            deliver,
        }),
        recharge,
    });
  } else if (group == "robot") {
    auto emergency = std::make_shared<ReactiveSequence>();
    for (int index = 0; index < 10; index++)
      emergency->addChild(std::make_shared<IsPositive>(blackboard_, "e" + std::to_string(index)));
    emergency->addChild(std::make_shared<Running>());

    auto steps = std::make_shared<Sequence>(&tick_);
    for (int index = 0; index < 30; index++) steps->addChild(std::make_shared<Counter>(10, &tick_));
    auto task = std::make_shared<ReactiveSequence>();
    for (int index = 0; index < 20; index++)
      task->addChild(std::make_shared<IsPositive>(blackboard_, "c" + std::to_string(index)));
    task->addChild(steps);

    root = composite<ReactiveSelector>({ emergency, task, std::make_shared<Running>() });
  } else if (::contest::is_contest(group)) {
    root = build_contest(::contest::load(group));
  } else {
    return false;
  }

  tree_.setRoot(root);
  return true;
}

// 独自ロボコン. trees/spec/contests/ の記述から組み立てる. 状態を持つノードは、中断されて前の tick に
// tick されていなければ最初からやり直す
BrainTree::Node::Ptr Tree::build_contest(const ::contest::Spec& spec) {
  std::function<BrainTree::Node::Ptr(const ::contest::Node&)> make = [&](const ::contest::Node& node) -> BrainTree::Node::Ptr {
    const std::string& kind = node.kind;
    auto with_children = [&](auto composite) {
      for (const auto& child : node.children) composite->addChild(make(*child));
      return composite;
    };

    if (kind == "seq") return with_children(std::make_shared<Sequence>(&tick_));
    if (kind == "sel") return with_children(std::make_shared<Selector>(&tick_));
    if (kind == "par") return with_children(std::make_shared<contest::ParallelAll>(&tick_));
    if (kind == "guard" || kind == "if") {
      auto conditions = std::make_shared<contest::Conditions>(blackboard_, node.conditions);
      // guard は毎 tick 条件から評価し直し、if は入るときだけ条件を見る
      std::shared_ptr<BrainTree::Composite> composite;
      if (kind == "guard") {
        composite = std::make_shared<ReactiveSequence>();
      } else {
        composite = std::make_shared<Sequence>(&tick_);
      }
      composite->addChild(conditions);
      composite->addChild(make(*node.children[0]));
      return composite;
    }
    if (kind == "retry") return decorate(std::make_shared<Retry>(node.number, &tick_), make(*node.children[0]));
    if (kind == "work") return std::make_shared<contest::Work>(blackboard_, node.ticks, node.key, &tick_);
    if (kind == "wait") return std::make_shared<contest::WaitFor>(blackboard_, node.key, node.number, &tick_);
    if (kind == "try") return std::make_shared<contest::Try>(node.number, &tick_);
    if (kind == "compute") return std::make_shared<contest::Compute>(blackboard_, node);
    if (kind == "charge") return std::make_shared<contest::ChargeTo>(blackboard_, node.key, node.number);
    return std::make_shared<contest::Set>(blackboard_, node.assignments);
  };
  return make(*spec.root);
}

}  // namespace brain_tree_engine

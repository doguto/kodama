#include "builder/generator/node_generator.hpp"

#include <new>
#include <string>

#include "builtin/action/constant_action.hpp"
#include "builtin/action/script_action.hpp"
#include "builtin/control/fallback_node.hpp"
#include "builtin/control/if_else_node.hpp"
#include "builtin/control/parallel_all_node.hpp"
#include "builtin/control/parallel_node.hpp"
#include "builtin/control/sequence_node.hpp"
#include "builtin/control/sequence_with_memory_node.hpp"
#include "builtin/control/switch_node.hpp"
#include "builtin/control/sync_fallback_node.hpp"
#include "builtin/control/sync_sequence_node.hpp"
#include "builtin/decorator/delay_node.hpp"
#include "builtin/decorator/force_failure_node.hpp"
#include "builtin/decorator/force_success_node.hpp"
#include "builtin/decorator/if_node.hpp"
#include "builtin/decorator/inverter_node.hpp"
#include "builtin/decorator/keep_running_until_failure_node.hpp"
#include "builtin/decorator/repeat_node.hpp"
#include "builtin/decorator/retry_node.hpp"
#include "builtin/decorator/timeout_node.hpp"
#include "builtin/decorator/while_node.hpp"
#include "kodama/runtime/control.hpp"
#include "kodama/runtime/decorator.hpp"
#include "script/compile/compiler.hpp"

namespace kodama::builder {

namespace {

// まとめたノードには、子を添字ではなく直接渡す
template <typename T>
void set_direct_children(Node& parent, const std::vector<uint32_t>& children, const std::vector<NodePointer>& nodes) {
  std::vector<Node*> pointers;
  for (const uint32_t child : children) pointers.push_back(nodes[child].get());
  static_cast<T&>(parent).set_children(std::move(pointers));
}

}  // namespace

NodeGenerator::NodeGenerator(
  const ComponentRegistry& registry,
  const script::Environment& environment,
  Tree& tree,
  Blackboard& blackboard,
  Context& context,
  std::pmr::memory_resource& memory
)
    : environment_(environment),
      tree_(tree),
      blackboard_(blackboard),
      context_(context),
      memory_(memory),
      instantiator_(registry, blackboard, context, memory) {}

std::vector<NodePointer> NodeGenerator::generate(const ir::Node& root) {
  root.accept(*this);
  return std::move(nodes_);
}

template <typename T, typename... Arguments>
void NodeGenerator::place(Arguments&&... arguments) {
  add(NodePointer(new (memory_.allocate(sizeof(T), alignof(T))) T(std::forward<Arguments>(arguments)...)));
}

template <typename Base>
void NodeGenerator::place_component(const ir::Node& node, const std::string& type, const ir::Ports& ports) {
  auto component = instantiator_.instantiate(type, ports, to_string(node.location) + ": " + node.name + ": ");
  add(NodePointer(static_cast<Base*>(component.release())));
}

void NodeGenerator::add(NodePointer node) {
  node->context_ = &context_;
  node->index_ = (uint32_t)nodes_.size();
  nodes_.push_back(std::move(node));
}

void NodeGenerator::generate_child(const ir::SingleChildNode& node) {
  // 前順なので、次に作るノードが子になる
  static_cast<Decorator&>(*nodes_.back()).child_ = (uint32_t)nodes_.size();
  node.child->accept(*this);
}

void NodeGenerator::generate_children(const ir::MultipleChildrenNode& node) {
  auto& children = static_cast<Control&>(*nodes_.back()).children_;
  for (auto& child : node.children) {
    children.push_back((uint32_t)nodes_.size());
    child->accept(*this);
  }
}

std::unique_ptr<script::BooleanEvaluator> NodeGenerator::compile(const script::Expression& condition) const {
  return script::compile_condition(
      condition, environment_, blackboard_, [this](const script::Call& call) { return instantiator_.instantiate_condition(call); });
}

// Action か SyncAction
void NodeGenerator::visit(const ir::Action& node) { place_component<Node>(node, node.type, node.ports); }

void NodeGenerator::visit(const ir::Script& node) {
  place<builtin::ScriptAction>(script::compile_script(
      node.statements, environment_, blackboard_, [this](const script::Call& call) { return instantiator_.instantiate_condition(call); }));
}

void NodeGenerator::visit(const ir::Constant& node) { place<builtin::ConstantAction>(node.status); }

void NodeGenerator::visit(const ir::Decorator& node) {
  switch (node.kind) {
    case ir::DecoratorKind::Inverter: place<builtin::InverterNode>(); break;
    case ir::DecoratorKind::ForceSuccess: place<builtin::ForceSuccessNode>(); break;
    case ir::DecoratorKind::ForceFailure: place<builtin::ForceFailureNode>(); break;
    case ir::DecoratorKind::KeepRunningUntilFailure: place<builtin::KeepRunningUntilFailureNode>(); break;
  }
  generate_child(node);
}

void NodeGenerator::visit(const ir::Repeat& node) {
  place<builtin::RepeatNode>(node.limit);
  generate_child(node);
}

void NodeGenerator::visit(const ir::Retry& node) {
  place<builtin::RetryNode>(node.limit);
  generate_child(node);
}

void NodeGenerator::visit(const ir::Timeout& node) {
  place<builtin::TimeoutNode>(node.milliseconds);
  generate_child(node);
}

void NodeGenerator::visit(const ir::Delay& node) {
  place<builtin::DelayNode>(node.milliseconds);
  generate_child(node);
}

void NodeGenerator::visit(const ir::If& node) {
  place<builtin::IfNode>(compile(*node.condition), node.otherwise);
  generate_child(node);
}

void NodeGenerator::visit(const ir::While& node) {
  place<builtin::WhileNode>(compile(*node.condition), node.loop_count, node.otherwise);
  generate_child(node);
}

void NodeGenerator::visit(const ir::CustomDecorator& node) {
  place_component<Decorator>(node, node.type, node.ports);
  generate_child(node);
}

void NodeGenerator::visit(const ir::Control& node) {
  const size_t index = nodes_.size();
  switch (node.kind) {
    case ir::ControlKind::Sequence: place<builtin::SequenceNode>(); break;
    case ir::ControlKind::SequenceWithMemory: place<builtin::SequenceWithMemoryNode>(); break;
    case ir::ControlKind::Fallback: place<builtin::FallbackNode>(); break;
    case ir::ControlKind::SyncSequence: place<builtin::SyncSequenceNode>(); break;
    case ir::ControlKind::SyncFallback: place<builtin::SyncFallbackNode>(); break;
  }
  generate_children(node);

  Node& created = *nodes_[index];
  const std::vector<uint32_t>& children = static_cast<Control&>(created).children_;
  if (node.kind == ir::ControlKind::SyncSequence) set_direct_children<builtin::SyncSequenceNode>(created, children, nodes_);
  if (node.kind == ir::ControlKind::SyncFallback) set_direct_children<builtin::SyncFallbackNode>(created, children, nodes_);
}

void NodeGenerator::visit(const ir::Parallel& node) {
  place<builtin::ParallelNode>(tree_, node.children.size(), node.success_threshold, node.failure_threshold);
  generate_children(node);
}

void NodeGenerator::visit(const ir::ParallelAll& node) {
  place<builtin::ParallelAllNode>(tree_, node.children.size(), node.failure_threshold);
  generate_children(node);
}

void NodeGenerator::visit(const ir::IfElse& node) {
  place<builtin::IfElseNode>(compile(*node.condition));
  generate_children(node);
}

void NodeGenerator::visit(const ir::Switch& node) {
  std::vector<std::unique_ptr<script::BooleanEvaluator>> cases;
  for (auto& condition : node.cases) cases.push_back(compile(*condition));
  place<builtin::SwitchNode>(std::move(cases));
  generate_children(node);
}

void NodeGenerator::visit(const ir::CustomControl& node) {
  place_component<Control>(node, node.type, node.ports);
  generate_children(node);
}

}  // namespace kodama::builder

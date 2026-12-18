#include "builder/generator/generator.hpp"

#include <memory_resource>
#include <new>
#include <utility>

#include "builder/generator/flat_tree.hpp"
#include "builder/helper/key_notation_helper.hpp"
#include "kodama/runtime/action.hpp"
#include "kodama/runtime/control.hpp"
#include "kodama/component/condition.hpp"
#include "kodama/runtime/decorator.hpp"
#include "component/port_declaration_scope.hpp"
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
#include "script/compiler.hpp"

namespace kodama::builder {

namespace {

// 式の中の Condition の呼び出し
struct ConditionCall final : script::BooleanExpression {
  std::unique_ptr<Condition, ComponentDestroyer> condition;

  explicit ConditionCall(std::unique_ptr<Condition, ComponentDestroyer> condition) : condition(std::move(condition)) {}

  bool evaluate() const override { return condition->evaluate(); }
};

template <typename T, typename... Arguments>
NodePointer place(std::pmr::memory_resource& memory, Arguments&&... arguments) {
  return NodePointer(new (memory.allocate(sizeof(T), alignof(T))) T(std::forward<Arguments>(arguments)...));
}

std::string where(const ir::Node& node) { return to_string(node.location) + ": " + node.name + ": "; }

// ports の引数でポートをスロットへ結びつける。引数の無いポートはデフォルト値
void bind_ports(const std::vector<PortDeclaration>& declarations, const ir::Ports& ports, Blackboard& blackboard, const std::string& head) {
  for (auto& port : declarations) {
    const std::string name = port.fixed_key ? use_port_name(port.name) : port.name;
    const ir::Argument* argument = nullptr;
    for (auto& [port_name, given] : ports) {
      if (port_name == name) argument = &given;
    }

    SlotBase* slot;
    if (!argument) {
      if (!port.default_value.has_value()) throw Error(head + "missing port '" + port.name + "'");
      slot = blackboard.anonymous(*port.type);
      port.type->assign(*slot, port.default_value);
    } else if (argument->form == ir::Argument::Form::Key) {
      slot = blackboard.slot(argument->text, *port.type);
    } else {
      slot = blackboard.anonymous(*port.type);
      if (!port.type->parse || !port.type->parse(*slot, argument->text)) {
        throw Error(head + "port '" + port.name + "': cannot read '" + argument->text + "'");
      }
    }

    port.bind(port.port, slot);
  }
}

}  // namespace

std::unique_ptr<Tree> Generator::generate(const ir::Tree& tree, std::shared_ptr<Blackboard> blackboard) const {
  const FlatTree flat = flatten(*tree.root);

  // 型は Analyzer で確定・検査済み
  if (!tree.slot_layout.empty()) blackboard->allocate(tree.slot_layout);
  for (auto& [key, type] : tree.keys) blackboard->slot(key, *type);

  for (auto& variable : tree.variables) {
    if (!variable.initial_value) continue;

    SlotBase* slot = blackboard->find(variable.name);
    if (slot->version != 0) continue;

    if (!slot->type->parse(*slot, *variable.initial_value)) {
      throw Error(
          to_string(variable.location) + ": <Variable " + variable.name + ">: bad initial value '" + *variable.initial_value + "'");
    }
  }

  std::unique_ptr<Tree> out(new Tree(flat.nodes.size(), flat.max_depth, blackboard));
  Context& context = out->context_;
  std::pmr::memory_resource& node_memory = out->node_memory_;

  auto make = [&](const std::string& type, const ir::Ports& ports, const std::string& head) {
    const NodeSchema* schema = catalog_.find(type);
    if (!schema) throw Error(head + "unknown node type '" + type + "'");

    void* memory = node_memory.allocate(schema->factory.size, schema->factory.alignment);
    std::vector<PortDeclaration> declarations;
    std::unique_ptr<Component, ComponentDestroyer> object;
    try {
      PortDeclarationScope scope(declarations);
      object.reset(schema->factory.construct(memory));
    } catch (const std::exception& error) {
      throw Error(head + error.what());
    }

    bind_ports(declarations, ports, *blackboard, head);
    object->context_ = &context;
    return object;
  };

  const script::CallCompiler call = [&](const script::Expression& expression) -> std::unique_ptr<script::BooleanExpression> {
    ir::Ports ports;
    for (auto& argument : expression.arguments) {
      ports.emplace_back(argument.port, ir::Argument{argument.is_key ? ir::Argument::Form::Key : ir::Argument::Form::Literal, argument.text});
    }

    const std::string head = to_string(expression.location) + ": " + expression.text + ": ";
    auto object = make(expression.text, ports, head);
    return std::make_unique<ConditionCall>(std::unique_ptr<Condition, ComponentDestroyer>(static_cast<Condition*>(object.release())));
  };

  auto condition = [&](const script::Expression& expression) { return script::compile_condition(expression, tree.environment, *blackboard, call); };

  std::vector<NodePointer> nodes(flat.nodes.size());

  for (uint32_t index = 0; index < flat.nodes.size(); index++) {
    const FlatNode& node = flat.nodes[index];
    const ir::Node& source = *node.source;

    NodePointer created;

    // デコレータ・制御ノードなら、パラメータ・条件・ポートを持つ
    const ir::Decorator* decorator = ir::as<ir::Decorator>(source);
    const ir::Control* control = ir::as<ir::Control>(source);

    switch (node.kind) {
      case Kind::Action: {
        auto& action = static_cast<const ir::Action&>(source);
        // Action か SyncAction
        auto object = make(action.type, action.ports, where(source));
        created.reset(static_cast<Node*>(object.release()));
        break;
      }

      case Kind::Script: {
        auto& script = static_cast<const ir::Script&>(source);
        created = place<builtin::ScriptAction>(node_memory, script::compile_script(script.statements, tree.environment, *blackboard, call));
        break;
      }

      case Kind::Constant:
        created = place<builtin::ConstantAction>(node_memory, static_cast<const ir::Constant&>(source).status);
        break;

      case Kind::Sequence:
        created = place<builtin::SequenceNode>(node_memory);
        break;

      case Kind::SequenceWithMemory:
        created = place<builtin::SequenceWithMemoryNode>(node_memory);
        break;

      case Kind::Fallback:
        created = place<builtin::FallbackNode>(node_memory);
        break;

      case Kind::SyncSequence:
        created = place<builtin::SyncSequenceNode>(node_memory);
        break;

      case Kind::SyncFallback:
        created = place<builtin::SyncFallbackNode>(node_memory);
        break;

      case Kind::Parallel:
        created = place<builtin::ParallelNode>(node_memory, *out, control->children.size(), control->parameter, control->second_parameter);
        break;

      case Kind::ParallelAll:
        created = place<builtin::ParallelAllNode>(node_memory, *out, control->children.size(), control->second_parameter);
        break;

      case Kind::Inverter: created = place<builtin::InverterNode>(node_memory); break;
      case Kind::ForceSuccess: created = place<builtin::ForceSuccessNode>(node_memory); break;
      case Kind::ForceFailure: created = place<builtin::ForceFailureNode>(node_memory); break;
      case Kind::Repeat: created = place<builtin::RepeatNode>(node_memory, decorator->parameter); break;
      case Kind::Retry: created = place<builtin::RetryNode>(node_memory, decorator->parameter); break;
      case Kind::Timeout: created = place<builtin::TimeoutNode>(node_memory, decorator->parameter); break;
      case Kind::Delay: created = place<builtin::DelayNode>(node_memory, decorator->parameter); break;
      case Kind::KeepRunningUntilFailure: created = place<builtin::KeepRunningUntilFailureNode>(node_memory); break;

      case Kind::If:
        created = place<builtin::IfNode>(node_memory, condition(*decorator->condition), static_cast<Status>(decorator->second_parameter));
        break;

      case Kind::While:
        created = place<builtin::WhileNode>(node_memory, condition(*decorator->condition), decorator->parameter, static_cast<Status>(decorator->second_parameter));
        break;

      case Kind::IfElse:
        created = place<builtin::IfElseNode>(node_memory, condition(*control->cases.front()));
        break;

      case Kind::Switch: {
        std::vector<std::unique_ptr<script::BooleanExpression>> cases;
        for (auto& code : control->cases) cases.push_back(condition(*code));
        created = place<builtin::SwitchNode>(node_memory, std::move(cases));
        break;
      }

      case Kind::CustomDecorator: {
        auto object = make(decorator->type, decorator->ports, where(source));
        created.reset(static_cast<Decorator*>(object.release()));
        break;
      }

      case Kind::CustomControl: {
        auto object = make(control->type, control->ports, where(source));
        created.reset(static_cast<Control*>(object.release()));
        break;
      }
    }

    created->context_ = &context;
    created->index_ = index;
    if (is_decorator(node.kind)) static_cast<Decorator&>(*created).child_ = flat.first_child(index);

    if (is_control(node.kind)) {
      auto& children = static_cast<Control&>(*created).children_;
      for (uint32_t child = flat.first_child(index); child < node.end; child = flat.next_sibling(child)) children.push_back(child);
    }

    nodes[index] = std::move(created);
  }

  // まとめたノードには、子を添字ではなく直接渡す
  for (uint32_t index = 0; index < flat.nodes.size(); index++) {
    const Kind kind = flat.nodes[index].kind;
    if (kind != Kind::SyncSequence && kind != Kind::SyncFallback) continue;

    std::vector<Node*> children;
    for (uint32_t child = flat.first_child(index); child < flat.nodes[index].end; child = flat.next_sibling(child)) {
      children.push_back(nodes[child].get());
    }
    if (kind == Kind::SyncSequence) {
      static_cast<builtin::SyncSequenceNode&>(*nodes[index]).set_children(std::move(children));
    } else {
      static_cast<builtin::SyncFallbackNode&>(*nodes[index]).set_children(std::move(children));
    }
  }

  out->nodes_ = std::move(nodes);
  out->initialize();
  return out;
}

}  // namespace kodama::builder

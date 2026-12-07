#include "builder/generator/generator.hpp"

#include <memory_resource>
#include <new>
#include <utility>

#include "builder/generator/layout.hpp"
#include "kodama/runtime/action.hpp"
#include "kodama/component/condition.hpp"
#include "kodama/runtime/decorator.hpp"
#include "component/port_declaration_scope.hpp"
#include "runtime/node/builtin/constant_node.hpp"
#include "runtime/node/builtin/delay_node.hpp"
#include "runtime/node/builtin/if_else_node.hpp"
#include "runtime/node/builtin/if_node.hpp"
#include "runtime/node/builtin/keep_running_until_failure_node.hpp"
#include "runtime/node/builtin/parallel_node.hpp"
#include "runtime/node/builtin/repeat_node.hpp"
#include "runtime/node/builtin/script_node.hpp"
#include "runtime/node/builtin/sequence_node.hpp"
#include "runtime/node/builtin/status_map_node.hpp"
#include "runtime/node/builtin/switch_node.hpp"
#include "runtime/node/builtin/timeout_node.hpp"
#include "runtime/node/builtin/while_node.hpp"
#include "script/compiler.hpp"

namespace kodama::builder {

namespace {

// 式の中の Condition の呼び出し
struct ConditionCall final : script::BooleanExpression {
  std::unique_ptr<Condition, ComponentDestroyer> condition;
  Context& context;

  ConditionCall(std::unique_ptr<Condition, ComponentDestroyer> condition, Context& context)
      : condition(std::move(condition)), context(context) {}

  bool evaluate() const override { return condition->evaluate(context); }
};

template <typename T, typename... Arguments>
NodePointer place(std::pmr::memory_resource& memory, Arguments&&... arguments) {
  return NodePointer(new (memory.allocate(sizeof(T), alignof(T))) T(std::forward<Arguments>(arguments)...));
}

// IR を前順の配列にし、配列の各ノードの元になった IR を覚える
class Flattener final : public ir::Visitor {
 public:
  TreeDefinition definition;
  std::vector<const ir::Node*> sources;

  void visit(ir::Action& node) override { end(begin(node, Kind::Action, 0, 0)); }
  void visit(ir::Script& node) override { end(begin(node, Kind::Script, 0, 0)); }
  void visit(ir::Constant& node) override { end(begin(node, Kind::Script, 0, 0)); }

  void visit(ir::Decorator& node) override {
    const uint32_t index = begin(node, node.kind, node.parameter, node.second_parameter);
    node.child->accept(*this);
    end(index);
  }

  void visit(ir::Control& node) override {
    const uint32_t index = begin(node, node.kind, node.parameter, node.second_parameter);
    for (auto& child : node.children) child->accept(*this);
    end(index);
  }

 private:
  uint32_t begin(const ir::Node& node, Kind kind, int32_t parameter, int32_t second_parameter) {
    const uint32_t index = (uint32_t)definition.nodes.size();
    definition.nodes.push_back(NodeDefinition{kind, 0, parameter, second_parameter});
    sources.push_back(&node);
    return index;
  }

  void end(uint32_t index) { definition.nodes[index].end = (uint32_t)definition.nodes.size(); }
};

std::string where(const ir::Node& node) { return to_string(node.location) + ": " + node.name + ": "; }

// ports の引数でポートをスロットへ結びつける。引数の無いポートはデフォルト値
void bind_ports(const std::vector<PortDeclaration>& declarations, const ir::Ports& ports, Blackboard& blackboard, const std::string& head) {
  for (auto& port : declarations) {
    const ir::Argument* argument = nullptr;
    for (auto& [port_name, given] : ports) {
      if (port_name == port.name) argument = &given;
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
  Flattener flattener;
  tree.root->accept(flattener);
  compute_layout(flattener.definition);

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

  auto definition = std::make_shared<const TreeDefinition>(std::move(flattener.definition));
  std::unique_ptr<Tree> out(new Tree(definition, blackboard));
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
    return object;
  };

  script::CallCompiler call = [&](const script::Expression& expression) -> std::unique_ptr<script::BooleanExpression> {
    ir::Ports ports;
    for (auto& argument : expression.arguments) {
      ports.emplace_back(argument.port, ir::Argument{argument.is_key ? ir::Argument::Form::Key : ir::Argument::Form::Literal, argument.text});
    }

    const std::string head = to_string(expression.location) + ": " + expression.text + ": ";
    auto object = make(expression.text, ports, head);
    return std::make_unique<ConditionCall>(std::unique_ptr<Condition, ComponentDestroyer>(static_cast<Condition*>(object.release())), context);
  };

  auto condition = [&](const script::Code& code) { return script::compile_condition(code.condition, tree.environment, *blackboard, call); };

  std::vector<NodePointer> nodes(definition->size());

  for (uint32_t index = 0; index < definition->size(); index++) {
    const NodeDefinition& node = definition->nodes[index];
    const ir::Node& source = *flattener.sources[index];

    std::vector<uint32_t> children;
    for (uint32_t child = definition->first_child(index); child < node.end; child = definition->next_sibling(child)) children.push_back(child);

    const uint32_t first = definition->first_child(index);
    const Status otherwise = static_cast<Status>(node.second_parameter);
    NodePointer created;

    switch (node.kind) {
      case Kind::Action: {
        auto& action = static_cast<const ir::Action&>(source);
        auto object = make(action.type, action.ports, where(source));
        created.reset(static_cast<Action*>(object.release()));
        break;
      }

      case Kind::Script:
        if (auto* constant = ir::as<ir::Constant>(source)) {
          created = place<runtime::ConstantNode>(node_memory, constant->status);
        } else {
          auto& script = static_cast<const ir::Script&>(source);
          created = place<runtime::ScriptNode>(node_memory, script::compile_script(script.code->statements, tree.environment, *blackboard, call));
        }
        break;

      case Kind::Sequence:
      case Kind::SequenceWithMemory:
      case Kind::Fallback:
        created = place<runtime::SequenceNode>(node_memory, node.kind, std::move(children));
        break;

      case Kind::Parallel:
      case Kind::ParallelAll:
        created = place<runtime::ParallelNode>(node_memory, *out, node.kind == Kind::ParallelAll, children, definition->parallel_success_threshold[index],
                                                          definition->parallel_failure_threshold[index]);
        break;

      case Kind::Inverter: created = place<runtime::StatusMapNode>(node_memory, first, Status::Failure, Status::Success); break;
      case Kind::ForceSuccess: created = place<runtime::StatusMapNode>(node_memory, first, Status::Success, Status::Success); break;
      case Kind::ForceFailure: created = place<runtime::StatusMapNode>(node_memory, first, Status::Failure, Status::Failure); break;
      case Kind::Repeat: created = place<runtime::RepeatNode>(node_memory, first, true, node.parameter); break;
      case Kind::Retry: created = place<runtime::RepeatNode>(node_memory, first, false, node.parameter); break;
      case Kind::Timeout: created = place<runtime::TimeoutNode>(node_memory, first, node.parameter); break;
      case Kind::Delay: created = place<runtime::DelayNode>(node_memory, first, node.parameter); break;
      case Kind::KeepRunningUntilFailure: created = place<runtime::KeepRunningUntilFailureNode>(node_memory, first); break;

      case Kind::If:
        created = place<runtime::IfNode>(node_memory, condition(*static_cast<const ir::Decorator&>(source).condition), first, otherwise);
        break;

      case Kind::While:
        created = place<runtime::WhileNode>(node_memory, condition(*static_cast<const ir::Decorator&>(source).condition), first, otherwise);
        break;

      case Kind::IfElse: {
        auto& control = static_cast<const ir::Control&>(source);
        created = place<runtime::IfElseNode>(node_memory, condition(*control.cases.front()), children[0], children[1]);
        break;
      }

      case Kind::Switch: {
        auto& control = static_cast<const ir::Control&>(source);
        std::vector<std::unique_ptr<script::BooleanExpression>> cases;
        for (auto& code : control.cases) cases.push_back(condition(*code));
        created = place<runtime::SwitchNode>(node_memory, std::move(cases), std::move(children));
        break;
      }

      case Kind::CustomDecorator: {
        auto& decorator = static_cast<const ir::Decorator&>(source);
        auto object = make(decorator.type, decorator.ports, where(source));
        auto* created_decorator = static_cast<Decorator*>(object.release());
        created.reset(created_decorator);
        created_decorator->attach(*out, first);
        break;
      }
    }

    nodes[index] = std::move(created);
  }

  out->nodes_ = std::move(nodes);
  out->initialize();
  return out;
}

}  // namespace kodama::builder

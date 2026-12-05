#include "builder/generator/generator.hpp"

#include <optional>
#include <utility>

#include "builder/generator/layout.hpp"
#include "kodama/node/decorator.hpp"
#include "script/compiler.hpp"

namespace kodama::builder {

namespace {

struct ScriptLeaf final : Leaf {
  std::vector<std::unique_ptr<script::Assignment>> assignments_;

  explicit ScriptLeaf(std::vector<std::unique_ptr<script::Assignment>> assignments) : assignments_(std::move(assignments)) {}

  Status tick(Context&) override {
    for (auto& assignment : assignments_) assignment->execute();
    return Status::Success;
  }
};

struct ConditionLeaf final : Leaf {
  std::unique_ptr<script::BooleanExpression> condition_;

  explicit ConditionLeaf(script::CompiledCondition compiled) : condition_(std::move(compiled.expression)) {
    pure = true;
    dependencies = std::move(compiled.reads);
  }

  Status tick(Context&) override { return condition_->evaluate() ? Status::Success : Status::Failure; }
};

template <Status S>
struct ConstantLeaf final : Leaf {
  ConstantLeaf() { pure = true; }

  Status tick(Context&) override { return S; }
};

// 葉1つぶんの生成情報。平坦化した順に並ぶ
struct LeafPlan {
  // エラーに名前と位置を出すためのノード
  const ir::Node* owner;

  // 登録された種別
  std::string type;
  const ir::Ports* ports = nullptr;

  // スクリプト
  const script::Code* code = nullptr;

  // 定数
  std::optional<Status> constant;
};

// IR を行きがけ順の配列にする
class Flattener final : public ir::Visitor {
 public:
  TreeDefinition definition;
  std::vector<LeafPlan> plans;

  void visit(ir::Action& node) override { leaf(node, {&node, node.type, &node.ports}); }

  void visit(ir::Script& node) override { leaf(node, {&node, {}, nullptr, node.code.get()}); }

  void visit(ir::Constant& node) override { leaf(node, {&node, {}, nullptr, nullptr, node.status}); }

  void visit(ir::Decorator& node) override {
    const uint32_t index = begin(node, node.kind, node.parameter, node.second_parameter);

    if (node.kind == Kind::Precondition) {
      definition.nodes[index].leaf = (uint32_t)plans.size();
      plans.push_back({&node, {}, nullptr, node.condition.get()});
    } else if (node.kind == Kind::CustomDecorator) {
      definition.nodes[index].leaf = (uint32_t)plans.size();
      plans.push_back({&node, node.type, &node.ports});
    }

    node.child->accept(*this);
    end(index);
  }

  void visit(ir::Control& node) override {
    const uint32_t index = begin(node, node.kind, node.parameter, node.second_parameter);

    if (!node.cases.empty()) {
      definition.nodes[index].leaf = (uint32_t)plans.size();
      for (auto& code : node.cases) plans.push_back({&node, {}, nullptr, code.get()});
    }

    for (auto& child : node.children) child->accept(*this);
    end(index);
  }

 private:
  void leaf(const ir::Node& node, LeafPlan plan) {
    const uint32_t index = (uint32_t)definition.nodes.size();
    definition.nodes.push_back(Node{Kind::Leaf, index + 1, (uint32_t)plans.size()});
    definition.names.push_back(node.name);
    plans.push_back(std::move(plan));
  }

  uint32_t begin(const ir::Node& node, Kind kind, int32_t parameter, int32_t second_parameter) {
    const uint32_t index = (uint32_t)definition.nodes.size();
    definition.nodes.push_back(Node{kind, 0, 0, parameter, second_parameter});
    definition.names.push_back(node.name);
    return index;
  }

  void end(uint32_t index) { definition.nodes[index].end = (uint32_t)definition.nodes.size(); }
};

const ir::Argument* argument_of(const ir::Ports& ports, const std::string& name) {
  for (auto& [port_name, argument] : ports)
    if (port_name == name) return &argument;
  return nullptr;
}

}  // namespace

std::unique_ptr<Tree> Generator::generate(const ir::Tree& tree, std::shared_ptr<Blackboard> blackboard) const {
  auto where = [&](const ir::Node& node) {
    return to_string(node.location) + ": " + node.name + ": ";
  };

  Flattener flattener;
  tree.root->accept(flattener);
  flattener.definition.leaf_count = (uint32_t)flattener.plans.size();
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

    // 値が入ったことを記録する。Blackboard を共有する次の build が初期値で上書きせず、
    // 上書きした場合も、すでにあるツリーのメモと Reactive が変化に気づけるようにする
    slot->bump();
  }

  std::vector<std::unique_ptr<Leaf>> leaves(flattener.plans.size());

  for (size_t leaf_index = 0; leaf_index < flattener.plans.size(); leaf_index++) {
    const LeafPlan& plan = flattener.plans[leaf_index];

    if (plan.constant) {
      if (*plan.constant == Status::Success) leaves[leaf_index] = std::make_unique<ConstantLeaf<Status::Success>>();
      else leaves[leaf_index] = std::make_unique<ConstantLeaf<Status::Failure>>();
      continue;
    }

    if (plan.code) {
      if (plan.code->is_condition) {
        leaves[leaf_index] = std::make_unique<ConditionLeaf>(script::compile_condition(plan.code->condition, tree.environment, *blackboard));
      } else {
        leaves[leaf_index] = std::make_unique<ScriptLeaf>(script::compile_script(plan.code->statements, tree.environment, *blackboard));
      }
      continue;
    }

    const NodeSchema* schema = catalog_.find(plan.type);
    if (!schema) throw Error(where(*plan.owner) + "unknown node type '" + plan.type + "'");

    std::unique_ptr<Leaf> leaf;
    try {
      leaf = schema->make();
    } catch (const std::exception& error) {
      throw Error(where(*plan.owner) + error.what());
    }

    for (auto& port : leaf->ports()) {
      const ir::Argument* argument = argument_of(*plan.ports, port.name);
      SlotBase* slot;

      if (!argument) {
        if (!port.default_value.has_value()) throw Error(where(*plan.owner) + "missing port '" + port.name + "'");
        slot = blackboard->anonymous(*port.type);
        port.type->assign(*slot, port.default_value);
      } else if (argument->form == ir::Argument::Form::Key) {
        slot = blackboard->slot(argument->text, *port.type);
      } else {
        slot = blackboard->anonymous(*port.type);
        if (!port.type->parse || !port.type->parse(*slot, argument->text)) {
          throw Error(where(*plan.owner) + "port '" + port.name + "': cannot read '" + argument->text + "'");
        }
      }

      port.bind(port.port, slot);
      if (!port.output) leaf->dependencies.push_back(slot);
    }

    if (dynamic_cast<Decorator*>(leaf.get())) leaf->pure = false;
    leaves[leaf_index] = std::move(leaf);
  }

  auto definition = std::make_shared<const TreeDefinition>(std::move(flattener.definition));
  return std::unique_ptr<Tree>(new Tree(std::move(definition), std::move(leaves), std::move(blackboard)));
}

}  // namespace kodama::builder

#include "kodama/tree.hpp"

#include <charconv>
#include <cstdlib>
#include <utility>

#include "kodama/node/builtin.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/script/program.hpp"

namespace kodama {

namespace {
// リーフのコンストラクタに渡す Binder は、リーフ本体が生成される前に
// 入力スロットと pure かどうかをここへ記録する。
struct Staging final : Leaf {
  Status tick(Context&) override { return Status::Failure; }
};

struct ScriptLeaf final : Leaf {
  script::Program program_;
  explicit ScriptLeaf(script::Program program) : program_(std::move(program)) {}
  Status tick(Context&) override {
    program_.run();
    return Status::Success;
  }
};

struct ConditionLeaf final : Leaf {
  script::Program program_;
  explicit ConditionLeaf(script::Program program) : program_(std::move(program)) {
    pure = true;
    dependencies = program_.reads();
  }
  Status tick(Context&) override { return program_.test() ? Status::Success : Status::Failure; }
};

using script::Type;

SlotBase* make_slot(Blackboard& blackboard, const std::string& key, Type type) {
  switch (type) {
    case Type::Integer: return blackboard.slot<int64_t>(key);
    case Type::Double: return blackboard.slot<double>(key);
    case Type::Boolean: return blackboard.slot<bool>(key);
    case Type::String: return blackboard.slot<std::string>(key);
    case Type::Unknown: break;
  }
  return nullptr;
}

void set_initial_value(SlotBase* slot, const VariableDeclaration& declaration) {
  const std::string& text = declaration.initial_value;
  auto bad = [&] { throw Error("<Variable " + declaration.name + ">: bad initial value '" + text + "'"); };
  switch (script::slot_kind(*slot)) {
    case script::SlotKind::Boolean:
      if (text != "true" && text != "false") bad();
      static_cast<Slot<bool>*>(slot)->value = text == "true";
      break;
    case script::SlotKind::Integer32: static_cast<Slot<int32_t>*>(slot)->value = parse_value<int32_t>(text); break;
    case script::SlotKind::Integer64: static_cast<Slot<int64_t>*>(slot)->value = parse_value<int64_t>(text); break;
    case script::SlotKind::UnsignedInteger32: static_cast<Slot<uint32_t>*>(slot)->value = parse_value<uint32_t>(text); break;
    case script::SlotKind::Double: static_cast<Slot<double>*>(slot)->value = parse_value<double>(text); break;
    case script::SlotKind::Float: static_cast<Slot<float>*>(slot)->value = parse_value<float>(text); break;
    case script::SlotKind::String: static_cast<Slot<std::string>*>(slot)->value = text; break;
    case script::SlotKind::None: bad();
  }
}

// スクリプトの変数の型を決めてスロットを用意し、各スクリプトをコンパイルする
void bind_scripts(const TreeDefinition& definition, Blackboard& blackboard, std::vector<std::unique_ptr<Leaf>>& leaves) {
  std::vector<const script::Code*> codes;
  for (auto& leaf : definition.leaves)
    if (leaf.code) codes.push_back(leaf.code.get());
  if (codes.empty() && definition.variables.empty()) return;

  // 既存スロット（葉のポート・事前の set）と <Variable> 宣言を、型の決まった種にする
  script::Environment environment;
  auto seed = [&](const std::string& name) {
    if (environment.count(name)) return;
    if (SlotBase* slot = blackboard.find(name)) {
      Type type = script::type_of(script::slot_kind(*slot));
      if (type == Type::Unknown) throw Error("blackboard key '" + name + "' has a type scripts cannot use");
      environment[name] = {type, true};
    }
  };
  for (auto& declaration : definition.variables) {
    seed(declaration.name);
    auto found = environment.find(declaration.name);
    if (found != environment.end() && found->second.type != declaration.type)
      throw Error("<Variable " + declaration.name + "> is declared " + script::type_name(declaration.type) + " but the blackboard key is " +
                  script::type_name(found->second.type));
    environment[declaration.name] = {declaration.type, true};
  }
  for (auto* code : codes) script::collect_variables(*code, seed);
  script::infer(codes, environment, true);

  for (auto& [name, variable] : environment)
    if (!blackboard.find(name)) make_slot(blackboard, name, variable.type);
  for (auto& declaration : definition.variables) {
    SlotBase* slot = blackboard.find(declaration.name);
    if (declaration.has_initial_value && slot->version == 0) set_initial_value(slot, declaration);
  }
  for (size_t leaf_index = 0; leaf_index < definition.leaves.size(); leaf_index++) {
    const auto* code = definition.leaves[leaf_index].code.get();
    if (!code) continue;
    auto program = script::Program::compile(*code, environment, blackboard);
    if (code->is_condition) leaves[leaf_index] = std::make_unique<ConditionLeaf>(std::move(program));
    else leaves[leaf_index] = std::make_unique<ScriptLeaf>(std::move(program));
  }
}
}  // namespace

Tree::Tree(std::shared_ptr<const TreeDefinition> definition, const Registry& registry, std::shared_ptr<Blackboard> blackboard)
    : definition_(std::move(definition)), blackboard_(std::move(blackboard)) {
  if (!definition_) throw Error("null tree definition");
  leaves_.resize(definition_->leaves.size());
  // 葉を持つノード（Leaf・Precondition・Switch・Decorator）
  std::vector<uint32_t> owner(definition_->leaves.size(), 0);
  for (uint32_t node_index = 0; node_index < definition_->size(); node_index++) {
    const Node& node = definition_->nodes[node_index];
    const uint32_t count = node.kind == Kind::Switch ? (uint32_t)node.parameter
                           : (node.kind == Kind::Leaf || node.kind == Kind::Precondition || node.kind == Kind::Decorator) ? 1 : 0;
    for (uint32_t offset = 0; offset < count; offset++) owner[node.leaf + offset] = node_index;
  }
  // 1. 登録された葉（ポートのスロットが作られる）
  for (uint32_t leaf_index = 0; leaf_index < definition_->leaves.size(); leaf_index++) {
    const uint32_t node_index = owner[leaf_index];
    const Node& node = definition_->nodes[node_index];
    const LeafSpecification& specification = definition_->leaves[leaf_index];
    if (specification.code) continue;
    const auto* make = registry.find(specification.type);
    if (!make) make = builtin_registry().find(specification.type);
    if (!make) throw Error(definition_->names[node_index] + ": unknown node type '" + specification.type + "'");
    Staging staging;
    Binder binder(*blackboard_, specification.attributes, &staging);
    std::unique_ptr<Leaf> leaf;
    try {
      leaf = (*make)(binder);
    } catch (const Error& error) {
      throw Error(definition_->names[node_index] + ": " + error.what());
    }
    const bool is_decorator_leaf = dynamic_cast<Decorator*>(leaf.get()) != nullptr;
    if (node.kind == Kind::Decorator && !is_decorator_leaf)
      throw Error(definition_->names[node_index] + ": '" + specification.type + "' is a leaf and cannot have a child");
    if (node.kind != Kind::Decorator && is_decorator_leaf)
      throw Error(definition_->names[node_index] + ": '" + specification.type + "' is a decorator and needs exactly one child");
    leaf->dependencies = std::move(staging.dependencies);
    leaf->pure = !is_decorator_leaf && (leaf->pure || staging.pure);
    leaves_[leaf_index] = std::move(leaf);
  }
  // 2. スクリプト（ポートの型も含めて型検査してからコンパイル）
  bind_scripts(*definition_, *blackboard_, leaves_);
  invalidation_.initialize(*definition_, leaves_);
  executor_ = std::make_unique<Executor>(*definition_, leaves_, invalidation_, context_);
}

}  // namespace kodama

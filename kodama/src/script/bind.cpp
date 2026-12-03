#include "kodama/script/bind.hpp"

#include <utility>

#include "kodama/core/parse.hpp"
#include "kodama/script/program.hpp"

namespace kodama::script {

namespace {

struct ScriptLeaf final : Leaf {
  Program program_;

  explicit ScriptLeaf(Program program) : program_(std::move(program)) {}

  Status tick(Context&) override {
    program_.run();
    return Status::Success;
  }
};

struct ConditionLeaf final : Leaf {
  Program program_;

  explicit ConditionLeaf(Program program) : program_(std::move(program)) {
    pure = true;
    dependencies = program_.reads();
  }

  Status tick(Context&) override { return program_.test() ? Status::Success : Status::Failure; }
};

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

  switch (slot_kind(*slot)) {
    case SlotKind::Boolean:
      if (text != "true" && text != "false") bad();
      static_cast<Slot<bool>*>(slot)->value = text == "true";
      break;
    case SlotKind::Integer32:
      static_cast<Slot<int32_t>*>(slot)->value = parse_value<int32_t>(text);
      break;
    case SlotKind::Integer64:
      static_cast<Slot<int64_t>*>(slot)->value = parse_value<int64_t>(text);
      break;
    case SlotKind::UnsignedInteger32:
      static_cast<Slot<uint32_t>*>(slot)->value = parse_value<uint32_t>(text);
      break;
    case SlotKind::Double:
      static_cast<Slot<double>*>(slot)->value = parse_value<double>(text);
      break;
    case SlotKind::Float:
      static_cast<Slot<float>*>(slot)->value = parse_value<float>(text);
      break;
    case SlotKind::String:
      static_cast<Slot<std::string>*>(slot)->value = text;
      break;
    case SlotKind::None:
      bad();
  }
}

}  // namespace

void bind_scripts(const TreeDefinition& definition, Blackboard& blackboard, std::vector<std::unique_ptr<Leaf>>& leaves) {
  std::vector<const Code*> codes;
  for (auto& leaf : definition.leaves)
    if (leaf.code) codes.push_back(leaf.code.get());

  if (codes.empty() && definition.variables.empty()) return;

  // 既存スロット（葉のポート・事前の set）と <Variable> 宣言を、型の決まった種にする
  Environment environment;
  auto seed = [&](const std::string& name) {
    if (environment.count(name)) return;

    if (SlotBase* slot = blackboard.find(name)) {
      Type type = type_of(slot_kind(*slot));
      if (type == Type::Unknown) throw Error("blackboard key '" + name + "' has a type scripts cannot use");
      environment[name] = {type, true};
    }
  };

  for (auto& declaration : definition.variables) {
    seed(declaration.name);

    auto found = environment.find(declaration.name);
    if (found != environment.end() && found->second.type != declaration.type) {
      throw Error("<Variable " + declaration.name + "> is declared " + type_name(declaration.type) +
                  " but the blackboard key is " + type_name(found->second.type));
    }

    environment[declaration.name] = {declaration.type, true};
  }

  for (auto* code : codes) collect_variables(*code, seed);
  infer(codes, environment, true);

  for (auto& [name, variable] : environment)
    if (!blackboard.find(name)) make_slot(blackboard, name, variable.type);

  for (auto& declaration : definition.variables) {
    SlotBase* slot = blackboard.find(declaration.name);
    if (declaration.has_initial_value && slot->version == 0) set_initial_value(slot, declaration);
  }

  for (size_t leaf_index = 0; leaf_index < definition.leaves.size(); leaf_index++) {
    const auto* code = definition.leaves[leaf_index].code.get();
    if (!code) continue;

    auto program = Program::compile(*code, environment, blackboard);
    if (code->is_condition) leaves[leaf_index] = std::make_unique<ConditionLeaf>(std::move(program));
    else leaves[leaf_index] = std::make_unique<ScriptLeaf>(std::move(program));
  }
}

}  // namespace kodama::script

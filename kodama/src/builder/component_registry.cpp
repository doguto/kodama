#include "builder/component_registry.hpp"

#include <new>

#include "component/port_declaration_scope.hpp"
#include "builtin/action/always_failure_action.hpp"
#include "builtin/action/always_success_action.hpp"
#include "builtin/action/sleep_action.hpp"

namespace kodama::builder {

namespace {

void add_use(const std::string& id, ComponentCategory category, const PortDeclaration& declaration, ComponentSchema& schema) {
  const std::string& key = declaration.name;
  const char* kind = declaration.output ? "Use" : "ReadonlyUse";

  // XML の {key} の中身と同じ形だけを許す。'@' 付きは根のキー
  const std::string name = !key.empty() && key[0] == '@' ? key.substr(1) : key;
  if (name.empty() || name.find_first_of("{}@") != std::string::npos) {
    throw Error("node type '" + id + "' declares " + kind + " with an invalid key '" + key + "'");
  }
  for (auto& other : schema.uses) {
    if (other.key == key) throw Error("node type '" + id + "' declares key '" + key + "' twice");
  }
  if (category == ComponentCategory::Condition && declaration.output) {
    throw Error("condition '" + id + "' declares Use '" + key + "', but conditions cannot write");
  }

  schema.uses.push_back({key, declaration.output, declaration.type});
}

}  // namespace

void ComponentRegistry::add(const std::string& id, ComponentFactory factory, ComponentCategory category) {
  ComponentSchema schema;
  schema.category = category;

  // ポートはメンバが作られるときに宣言されるので、1つ作って読み取る
  std::vector<PortDeclaration> declarations;
  {
    const std::align_val_t alignment{factory.alignment};
    void* memory = ::operator new(factory.size, alignment);
    try {
      PortDeclarationScope scope(declarations);
      factory.construct(memory)->~Component();
    } catch (...) {
      ::operator delete(memory, alignment);
      throw;
    }
    ::operator delete(memory, alignment);
  }

  for (auto& port : declarations) {
    if (port.fixed_key) {
      add_use(id, category, port, schema);
      continue;
    }

    for (auto& other : schema.ports) {
      if (other.name == port.name) throw Error("node type '" + id + "' declares port '" + port.name + "' twice");
    }
    if (category == ComponentCategory::Condition && port.output) {
      throw Error("condition '" + id + "' declares output port '" + port.name + "', but conditions cannot write");
    }
    schema.ports.push_back({port.name, port.output, port.type, port.default_value.has_value()});
  }

  schema.factory = std::move(factory);
  schemas_[id] = std::move(schema);
}

void ComponentRegistry::mark_constant(const std::string& id, const Status status) { schemas_.at(id).constant = status; }

const ComponentSchema* ComponentRegistry::find(const std::string_view id) const {
  const auto found = schemas_.find(std::string(id));
  return found == schemas_.end() ? nullptr : &found->second;
}

void add_builtin_actions(ComponentRegistry& registry) {
  registry.add<builtin::AlwaysSuccessAction>("AlwaysSuccess", ComponentCategory::SyncAction);
  registry.add<builtin::AlwaysFailureAction>("AlwaysFailure", ComponentCategory::SyncAction);
  registry.mark_constant("AlwaysSuccess", Status::Success);
  registry.mark_constant("AlwaysFailure", Status::Failure);
  registry.add<builtin::SleepAction>("Sleep", ComponentCategory::Action);
  registry.add<builtin::SleepAction>("Wait", ComponentCategory::Action);
}

}  // namespace kodama::builder

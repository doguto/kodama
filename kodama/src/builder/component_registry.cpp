#include "builder/component_registry.hpp"

#include <new>

#include "component/port_declaration_scope.hpp"
#include "builtin/action/always_failure_action.hpp"
#include "builtin/action/always_success_action.hpp"
#include "builtin/action/sleep_action.hpp"

namespace kodama::builder {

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

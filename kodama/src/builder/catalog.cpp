#include "builder/catalog.hpp"

#include <new>

#include "component/port_declaration_scope.hpp"
#include "builtin/action/always_failure_action.hpp"
#include "builtin/action/always_success_action.hpp"
#include "builtin/action/sleep_action.hpp"

namespace kodama::builder {

const NodeSchema::Port* NodeSchema::port(const std::string_view name) const {
  for (auto& port : ports)
    if (port.name == name) return &port;
  return nullptr;
}

namespace {

void add_use(const std::string& id, NodeCategory category, const PortDeclaration& declaration, NodeSchema& schema) {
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
  if (category == NodeCategory::Condition && declaration.output) {
    throw Error("condition '" + id + "' declares Use '" + key + "', but conditions cannot write");
  }

  schema.uses.push_back({key, declaration.output, declaration.type});
}

}  // namespace

void NodeCatalog::add(const std::string& id, ComponentFactory factory, NodeCategory category) {
  NodeSchema schema;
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
    if (category == NodeCategory::Condition && port.output) {
      throw Error("condition '" + id + "' declares output port '" + port.name + "', but conditions cannot write");
    }
    schema.ports.push_back({port.name, port.output, port.type, port.default_value.has_value()});
  }

  schema.factory = std::move(factory);
  schemas_[id] = std::move(schema);
}

void NodeCatalog::mark_constant(const std::string& id, const Status status) { schemas_.at(id).constant = status; }

const NodeSchema* NodeCatalog::find(const std::string_view id) const {
  const auto found = schemas_.find(std::string(id));
  return found == schemas_.end() ? nullptr : &found->second;
}

void add_builtin_actions(NodeCatalog& catalog) {
  catalog.add<builtin::AlwaysSuccessAction>("AlwaysSuccess", NodeCategory::SyncAction);
  catalog.add<builtin::AlwaysFailureAction>("AlwaysFailure", NodeCategory::SyncAction);
  catalog.mark_constant("AlwaysSuccess", Status::Success);
  catalog.mark_constant("AlwaysFailure", Status::Failure);
  catalog.add<builtin::SleepAction>("Sleep", NodeCategory::Action);
  catalog.add<builtin::SleepAction>("Wait", NodeCategory::Action);
}

}  // namespace kodama::builder

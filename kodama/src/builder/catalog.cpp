#include "builder/catalog.hpp"

namespace kodama {

const NodeSchema::Port* NodeSchema::port(const std::string_view name) const {
  for (auto& port : ports)
    if (port.name == name) return &port;
  return nullptr;
}

void NodeCatalog::add(const std::string& id, std::function<std::unique_ptr<PortOwner>()> make, NodeCategory category) {
  NodeSchema schema;
  schema.category = category;

  // ポートはメンバが作られるときに登録されるので、1つ作って読み取る
  auto probe = make();
  for (auto& port : probe->ports()) {
    for (auto& other : schema.ports) {
      if (other.name == port.name) throw Error("node type '" + id + "' declares port '" + port.name + "' twice");
    }
    if (category == NodeCategory::Condition && port.output) {
      throw Error("condition '" + id + "' declares output port '" + port.name + "', but conditions cannot write");
    }
    schema.ports.push_back({port.name, port.output, port.type, port.default_value.has_value()});
  }

  schema.make = std::move(make);
  schemas_[id] = std::move(schema);
}

void NodeCatalog::mark_constant(const std::string& id, const Status status) { schemas_.at(id).constant = status; }

const NodeSchema* NodeCatalog::find(const std::string_view id) const {
  const auto found = schemas_.find(std::string(id));
  return found == schemas_.end() ? nullptr : &found->second;
}

}  // namespace kodama

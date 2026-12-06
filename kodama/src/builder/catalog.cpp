#include "builder/catalog.hpp"

namespace kodama {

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

}  // namespace kodama

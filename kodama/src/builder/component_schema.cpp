#include "builder/component_schema.hpp"

namespace kodama::builder {

const ComponentSchema::Port* ComponentSchema::port(const std::string_view name) const {
  for (auto& port : ports)
    if (port.name == name) return &port;
  return nullptr;
}

}  // namespace kodama::builder

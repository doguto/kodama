#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> replace_with_constant_node(Status status, const ir::Node& origin) {
  auto out = std::make_unique<ir::Constant>();
  out->name = origin.name;
  out->location = origin.location;
  out->status = status;
  return out;
}

std::optional<Status> constant_status(const ir::Node& node) {
  const ir::Constant* constant = ir::as<ir::Constant>(node);
  if (!constant) return std::nullopt;
  return constant->status;
}

}  // namespace kodama::builder

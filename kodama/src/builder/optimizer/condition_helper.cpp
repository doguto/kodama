#include "builder/optimizer/condition_helper.hpp"

namespace kodama::builder {

const ir::Script* as_condition(const ir::Node& node) {
  auto* script = ir::as<ir::Script>(node);
  return script && script->code->is_condition ? script : nullptr;
}

std::optional<Status> constant_status(const ir::Node& node) {
  const ir::Constant* constant = ir::as<ir::Constant>(node);
  if (!constant) return std::nullopt;
  return constant->status;
}

}  // namespace kodama::builder

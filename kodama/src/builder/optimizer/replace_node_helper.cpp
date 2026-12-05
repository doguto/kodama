#include "builder/optimizer/replace_node_helper.hpp"

#include <utility>

#include "builder/optimizer/script_fold_optimizer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> replace_with_condition_node(script::Expression condition, const ir::Node& origin) {
  ScriptFoldOptimizer().optimize(condition);
  if (const bool* value = literal_boolean(condition)) return replace_with_constant_node(*value ? Status::Success : Status::Failure, origin);

  auto code = std::make_shared<script::Code>();
  code->file = origin.location.file ? *origin.location.file : std::string();
  code->is_condition = true;
  code->condition = std::move(condition);

  auto out = std::make_unique<ir::Script>();
  out->name = origin.name;
  out->location = origin.location;
  out->code = std::move(code);
  return out;
}

std::unique_ptr<ir::Node> replace_with_constant_node(Status status, const ir::Node& origin) {
  auto out = std::make_unique<ir::Constant>();
  out->name = origin.name;
  out->location = origin.location;
  out->status = status;
  return out;
}

}  // namespace kodama::builder

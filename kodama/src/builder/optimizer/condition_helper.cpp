#include "builder/optimizer/condition_helper.hpp"

#include <utility>

#include "script/fold.hpp"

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

std::unique_ptr<ir::Node> make_condition(script::Expression condition, const ir::Node& origin) {
  script::fold_constants(condition);
  if (const bool* value = script::literal_boolean(condition)) return make_constant(*value ? Status::Success : Status::Failure, origin);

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

std::unique_ptr<ir::Node> make_constant(Status status, const ir::Node& origin) {
  auto out = std::make_unique<ir::Constant>();
  out->name = origin.name;
  out->location = origin.location;
  out->status = status;
  return out;
}

void fold_constants(std::shared_ptr<script::Code>& code) {
  if (code.use_count() != 1) code = std::make_shared<script::Code>(*code);
  script::fold_constants(*code);
}

}  // namespace kodama::builder

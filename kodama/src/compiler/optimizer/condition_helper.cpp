#include "compiler/optimizer/condition_helper.hpp"

#include <utility>

#include "script/fold.hpp"

namespace kodama::optimizer {

const ir::Script* as_condition(const ir::Node& node) {
  auto* script = ir::as<ir::Script>(node);
  return script && script->code->is_condition ? script : nullptr;
}

std::optional<Status> constant_status(const ir::Node& node) {
  const ir::Script* condition = as_condition(node);
  if (!condition) return std::nullopt;

  const bool* value = script::literal_boolean(condition->code->condition);
  if (!value) return std::nullopt;

  return *value ? Status::Success : Status::Failure;
}

std::unique_ptr<ir::Node> make_condition(script::Expression condition, const ir::Node& origin) {
  script::fold_constants(condition);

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
  script::Expression literal;
  literal.location = origin.location;
  literal.literal_type = script::Type::Boolean;
  literal.boolean = status == Status::Success;
  return make_condition(std::move(literal), origin);
}

void fold_constants(std::shared_ptr<script::Code>& code) {
  if (code.use_count() != 1) code = std::make_shared<script::Code>(*code);
  script::fold_constants(*code);
}

}  // namespace kodama::optimizer

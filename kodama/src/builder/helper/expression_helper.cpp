#include "builder/helper/expression_helper.hpp"

namespace kodama::builder {

bool is_literal(const script::Expression& expression) {
  return expression.operation == script::Operation::Literal && !expression.flexible;
}

const bool* literal_boolean(const script::Expression& expression) {
  if (!is_literal(expression) || expression.literal_type != script::Type::Boolean) return nullptr;
  return &expression.boolean;
}

}  // namespace kodama::builder

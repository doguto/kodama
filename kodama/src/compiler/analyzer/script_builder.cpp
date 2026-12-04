#include "compiler/analyzer/script_builder.hpp"

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/scope.hpp"
#include "compiler/analyzer/script_literal.hpp"
#include "script/parser.hpp"

namespace kodama::analyzer {

using xml::Element;

namespace {

std::string file_of(const Location& location) { return location.file ? *location.file : std::string(); }

std::vector<Location> locations(const Element& element, std::string_view key) {
  if (auto* positions = element.positions_of(key)) return *positions;
  return {};
}

}  // namespace

std::shared_ptr<script::Code> ScriptBuilder::code(const Element& element, const char* key, bool condition) {
  const std::string* source = element.get_attribute_value(key);
  if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");

  auto code = condition ? script::parse_condition(*source, file_of(element.location), locations(element, key))
                        : script::parse_script(*source, file_of(element.location), locations(element, key));

  if (condition) check_variables(code->condition);

  for (auto& statement : code->statements) {
    if (!statement.variable.empty() && statement.variable[0] == '@') fail(statement.location, at_message);

    check_variables(statement.value);
    context_.usage.written.insert(statement.variable);
  }

  context_.usage.codes.push_back(code.get());
  return code;
}

std::shared_ptr<script::Code> ScriptBuilder::case_condition(const std::string& variable, const std::string& case_value, const Location& location) {
  auto code = std::make_shared<script::Code>();
  code->file = file_of(location);
  code->is_condition = true;
  code->condition.operation = script::Operation::Equal;
  code->condition.location = location;
  code->condition.children.push_back(operand(variable, location));

  // BT.CPP と同じく "1" を string とも int とも比べられるよう、変数の型に合わせて読む
  script::Expression case_expression = operand(case_value, location);
  if (case_expression.operation == script::Operation::Literal) {
    case_expression.flexible = true;
    case_expression.literal_type = script::Type::String;
    case_expression.text = case_value;
  }

  code->condition.children.push_back(std::move(case_expression));
  context_.usage.codes.push_back(code.get());
  return code;
}

void ScriptBuilder::check_variables(const script::Expression& expression) const {
  for (auto& child : expression.children) check_variables(child);
  if (expression.operation == script::Operation::Variable && !expression.text.empty() && expression.text[0] == '@') {
    fail(expression.location, at_message);
  }
}

script::Expression ScriptBuilder::operand(const std::string& raw, const Location& location) const {
  script::Expression expression;
  expression.location = location;

  if (!is_key(raw)) {
    make_literal(expression, raw, script::Type::Unknown);
    return expression;
  }

  expression.operation = script::Operation::Variable;
  expression.text = strip_braces(raw);
  check_variables(expression);
  return expression;
}

}  // namespace kodama::analyzer

#include "builder/analyzer/script_builder.hpp"

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/script_literal.hpp"
#include "builder/helper/key_notation_helper.hpp"
#include "builder/type_name.hpp"
#include "script/parser.hpp"

namespace kodama::builder {

using xml::Element;

namespace {

std::string file_of(const Location& location) { return location.file ? *location.file : std::string(); }

std::vector<Location> locations(const Element& element, std::string_view key) {
  if (auto* positions = element.positions_of(key)) return *positions;
  return {};
}

const std::string& source_of(const Element& element, const char* key) {
  const std::string* source = element.get_attribute_value(key);
  if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");
  return *source;
}

}  // namespace

std::unique_ptr<script::Expression> ScriptBuilder::build_condition(const Element& element) {
  auto condition = std::make_unique<script::Expression>(
      script::parse_condition(source_of(element, "if"), file_of(element.location), locations(element, "if")));
  check_expression(*condition);

  context_.usage.conditions.push_back(condition.get());
  return condition;
}

std::vector<script::Statement> ScriptBuilder::build_script(const Element& element) {
  auto statements = script::parse_script(source_of(element, "code"), file_of(element.location), locations(element, "code"));

  for (auto& statement : statements) {
    if (is_root_key(statement.variable)) fail(statement.location, at_message);

    check_expression(statement.value);
    context_.usage.written.insert(statement.variable);
  }

  return statements;
}

std::unique_ptr<script::Expression> ScriptBuilder::case_condition(const std::string& variable, const std::string& case_value, const Location& location) {
  auto condition = std::make_unique<script::Expression>();
  condition->operation = script::Operation::Equal;
  condition->location = location;
  condition->children.push_back(operand(variable, location));

  // BT.CPP と同じく "1" を string とも int とも比べられるよう、変数の型に合わせて読む
  script::Expression case_expression = operand(case_value, location);
  if (case_expression.operation == script::Operation::Literal) {
    case_expression.flexible = true;
    case_expression.literal_type = script::Type::String;
    case_expression.text = case_value;
  }

  condition->children.push_back(std::move(case_expression));
  context_.usage.conditions.push_back(condition.get());
  return condition;
}

void ScriptBuilder::check_expression(const script::Expression& expression) {
  for (auto& child : expression.children) check_expression(child);

  if (expression.operation == script::Operation::Variable && is_root_key(expression.text)) {
    fail(expression.location, at_message);
  }

  if (expression.operation != script::Operation::Call) return;

  const NodeSchema* schema = context_.global.catalog.find(expression.text);
  if (!schema && context_.global.strict) fail(expression.location, "unknown condition '" + expression.text + "'");
  if (schema && schema->category != NodeCategory::Condition) {
    fail(expression.location, "'" + expression.text + "' is not a condition (register it with register_condition)");
  }

  const auto& arguments = expression.arguments;
  for (size_t index = 0; index < arguments.size(); index++) {
    const script::CallArgument& argument = arguments[index];

    for (size_t other = 0; other < index; other++) {
      if (arguments[other].port == argument.port) fail(argument.location, "argument '" + argument.port + "' is given twice");
    }
    if (argument.is_key && is_root_key(argument.text)) fail(argument.location, at_message);

    if (!schema) {
      if (argument.is_key) context_.usage.key_uses.push_back({argument.text, nullptr, argument.location});
      continue;
    }

    const NodeSchema::Port* port = schema->port(argument.port);
    if (!port) fail(argument.location, expression.text + " has no port '" + argument.port + "'");

    const std::string description = "port '" + argument.port + "' of " + expression.text;
    if (argument.is_key) {
      context_.usage.key_uses.push_back({argument.text, port->type, argument.location});
    } else if (!port->type->parse) {
      fail(argument.location, description + " is " + type_name(*port->type) + ", which cannot be written as a literal");
    } else if (!context_.global.literals.readable(*port->type, argument.text)) {
      fail(argument.location, description + ": cannot read '" + argument.text + "' as " + type_name(*port->type));
    }
  }

  if (!schema) return;

  for (auto& port : schema->ports) {
    if (port.has_default) continue;

    bool given = false;
    for (auto& argument : arguments) given |= argument.port == port.name;
    if (!given) fail(expression.location, expression.text + " requires argument '" + port.name + "'");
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
  if (is_root_key(expression.text)) fail(location, at_message);
  return expression;
}

}  // namespace kodama::builder

#include "builder/analyzer/script_builder.hpp"

#include <algorithm>
#include <memory>
#include <string_view>

#include "builder/analyzer/diagnostics.hpp"
#include "builder/analyzer/key_notation.hpp"
#include "builder/type_name.hpp"
#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/case_literal.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/unary.hpp"
#include "script/ast/variable.hpp"
#include "script/parser/literal_reader.hpp"
#include "script/parser/parser.hpp"

namespace kodama::builder {

using xml::Element;

namespace {

std::string file_name_of(const Element& element) { return element.location.file ? *element.location.file : std::string(); }

// 属性の値の各文字の、元ファイル上の位置
std::vector<Location> positions_of(const Element& element, const std::string_view attribute_name) {
  const std::vector<Location>* positions = element.positions_of(attribute_name);
  return positions ? *positions : std::vector<Location>();
}

}  // namespace

script::ExpressionPointer ScriptBuilder::build_condition(const Element& element) {
  script::ExpressionPointer condition =
      script::parse_condition(require_attribute(element, "if"), file_name_of(element), positions_of(element, "if"));

  check_expression(*condition);
  context_.usage.conditions.push_back(condition);
  return condition;
}

std::vector<script::Statement> ScriptBuilder::build_statements(const Element& element) {
  std::vector<script::Statement> statements =
      script::parse_statements(require_attribute(element, "code"), file_name_of(element), positions_of(element, "code"));

  for (auto& statement : statements) {
    if (is_root_key(statement.variable)) fail(statement.location, root_key_message);
    check_expression(*statement.value);

    context_.usage.written.insert(statement.variable);
    context_.usage.statements.push_back(statement);
  }
  return statements;
}

script::ExpressionPointer ScriptBuilder::build_case_condition(
  const std::string& variable, const std::string& case_value, const Location& location
) {
  // "{key}" なら変数、それ以外はリテラル
  auto operand = [&](const std::string& text, const script::ExpressionPointer& literal) -> script::ExpressionPointer {
    if (!is_key(text)) return literal;
    if (is_root_key(strip_braces(text))) fail(location, root_key_message);
    return std::make_shared<script::Variable>(location, strip_braces(text));
  };

  auto condition = std::make_shared<script::Binary>(
      location,
      script::BinaryOperator::Equal,
      operand(variable, script::read_literal(location, variable, script::Type::Unknown)),
      // BT.CPP と同じく "1" を string とも int とも比べられるよう、変数の型に合わせて読む
      operand(case_value, std::make_shared<script::CaseLiteral>(location, case_value)));

  context_.usage.conditions.push_back(condition);
  return condition;
}

void ScriptBuilder::check_expression(const script::Expression& expression) {
  if (auto* variable = as<script::Variable>(expression); variable && is_root_key(variable->key)) fail(variable->location, root_key_message);
  if (auto* call = as<script::Call>(expression)) check_call(*call);
  if (auto* unary = as<script::Unary>(expression)) check_expression(*unary->operand);

  if (auto* binary = as<script::Binary>(expression)) {
    check_expression(*binary->left);
    check_expression(*binary->right);
  }

  if (auto* conditional = as<script::Conditional>(expression)) {
    check_expression(*conditional->condition);
    check_expression(*conditional->when_true);
    check_expression(*conditional->when_false);
  }
}

void ScriptBuilder::check_call(const script::Call& call) {
  const ComponentSchema* schema = context_.global.registry.find(call.condition);
  if (!schema && context_.global.strict) fail(call.location, "unknown condition '" + call.condition + "'");
  if (schema && schema->category != ComponentCategory::Condition) {
    fail(call.location, "'" + call.condition + "' is not a condition (register it with register_condition)");
  }

  const auto& arguments = call.arguments;
  for (auto argument = arguments.begin(); argument != arguments.end(); ++argument) {
    const bool is_repeated = std::any_of(arguments.begin(), argument, [&](auto& other) { return other.port == argument->port; });
    if (is_repeated) fail(argument->location, "argument '" + argument->port + "' is given twice");

    check_argument(call, *argument, schema);
  }

  if (!schema) return;
  for (auto& port : schema->ports) {
    if (port.has_default) continue;

    const bool is_given = std::any_of(arguments.begin(), arguments.end(), [&](auto& argument) { return argument.port == port.name; });
    if (!is_given) fail(call.location, call.condition + " requires argument '" + port.name + "'");
  }
}

void ScriptBuilder::check_argument(const script::Call& call, const script::CallArgument& argument, const ComponentSchema* schema) {
  if (argument.is_key && is_root_key(argument.text)) fail(argument.location, root_key_message);

  const ComponentSchema::Port* port = schema ? schema->port(argument.port) : nullptr;
  if (schema && !port) fail(argument.location, call.condition + " has no port '" + argument.port + "'");

  if (argument.is_key) {
    context_.usage.key_uses.push_back({argument.text, port ? port->type : nullptr, argument.location});
  } else if (port) {
    const std::string description = "port '" + argument.port + "' of " + call.condition;
    context_.global.literals.check(argument.location, description, *port->type, type_name(*port->type), argument.text);
  }
}

}  // namespace kodama::builder

#include "builder/analyzer/script_builder.hpp"

#include <algorithm>
#include <memory>
#include <string_view>
#include <utility>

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
      resolve(script::parse_condition(require_attribute(element, "if"), file_name_of(element), positions_of(element, "if")));

  context_.usage.conditions.push_back(condition);
  return condition;
}

std::vector<script::Statement> ScriptBuilder::build_statements(const Element& element) {
  std::vector<script::Statement> statements =
      script::parse_statements(require_attribute(element, "code"), file_name_of(element), positions_of(element, "code"));

  for (auto& statement : statements) {
    if (is_root_key(statement.variable)) fail(statement.location, root_key_message);
    statement.value = resolve(statement.value);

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

script::ExpressionPointer ScriptBuilder::resolve(const script::ExpressionPointer& expression) {
  if (auto* variable = as<script::Variable>(*expression); variable && is_root_key(variable->key)) fail(variable->location, root_key_message);
  if (auto* call = as<script::Call>(*expression)) return resolve_call(expression, *call);

  if (auto* unary = as<script::Unary>(*expression)) {
    return std::make_shared<script::Unary>(unary->location, unary->unary_operator, resolve(unary->operand));
  }

  // 誤りが複数あれば前から順に見つけるよう、部分式を1つずつ調べる
  if (auto* binary = as<script::Binary>(*expression)) {
    script::ExpressionPointer left = resolve(binary->left);
    script::ExpressionPointer right = resolve(binary->right);
    return std::make_shared<script::Binary>(binary->location, binary->binary_operator, std::move(left), std::move(right));
  }

  if (auto* conditional = as<script::Conditional>(*expression)) {
    script::ExpressionPointer condition = resolve(conditional->condition);
    script::ExpressionPointer when_true = resolve(conditional->when_true);
    script::ExpressionPointer when_false = resolve(conditional->when_false);
    return std::make_shared<script::Conditional>(
        conditional->location, std::move(condition), std::move(when_true), std::move(when_false));
  }

  return expression;
}

script::ExpressionPointer ScriptBuilder::resolve_call(const script::ExpressionPointer& expression, const script::Call& call) {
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

  if (!schema) return expression;
  for (auto& port : schema->ports) {
    if (port.has_default) continue;

    const bool is_given = std::any_of(arguments.begin(), arguments.end(), [&](auto& argument) { return argument.port == port.name; });
    if (!is_given) fail(call.location, call.condition + " requires argument '" + port.name + "'");
  }

  if (schema->uses.empty()) return expression;

  // ReadonlyUse は、引数に {key} と書いたのと同じに扱う
  std::vector<script::CallArgument> resolved_arguments = arguments;
  for (auto& use : schema->uses) {
    add_use(context_.usage, use, call.location);
    resolved_arguments.push_back({use_port_name(use.key), true, use.key, call.location});
  }
  return std::make_shared<script::Call>(call.location, call.condition, std::move(resolved_arguments));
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

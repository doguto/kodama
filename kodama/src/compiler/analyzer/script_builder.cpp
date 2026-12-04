#include "compiler/analyzer/script_builder.hpp"

#include <charconv>
#include <cstdlib>

#include "compiler/analyzer/diagnostics.hpp"
#include "compiler/analyzer/key_type.hpp"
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

std::shared_ptr<script::Code> ScriptBuilder::code(const Element& element, const char* key, bool condition, const Scope& scope) {
  const std::string* source = element.attribute(key);
  if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");

  auto code = condition ? script::parse_condition(*source, file_of(element.location), locations(element, key))
                        : script::parse_script(*source, file_of(element.location), locations(element, key));

  if (condition) remap(code->condition, scope);

  for (auto& statement : code->statements) {
    if (!statement.variable.empty() && statement.variable[0] == '@') fail(statement.location, at_message);

    remap(statement.value, scope);

    std::string resolved = scope.value("{" + statement.variable + "}");
    if (!is_key(resolved)) {
      fail(
          statement.location,
          "cannot assign to '" + statement.variable + "': the SubTree argument is the literal '" + resolved + "'");
    }

    statement.variable = strip_braces(resolved);
    context_.usage.written.insert(statement.variable);
  }

  context_.usage.codes.push_back(code.get());
  return code;
}

std::shared_ptr<script::Code> ScriptBuilder::case_condition(
    const std::string& variable, const std::string& case_value, const Scope& scope, Location location) {
  auto code = std::make_shared<script::Code>();
  code->file = file_of(location);
  code->is_condition = true;
  code->condition.operation = script::Operation::Equal;
  code->condition.location = location;
  code->condition.children.push_back(operand(variable, scope, location));

  // BT.CPP と同じく "1" を string とも int とも比べられるよう、変数の型に合わせて読む
  script::Expression case_expression = operand(case_value, scope, location);
  if (case_expression.operation == script::Operation::Literal) {
    case_expression.flexible = true;
    case_expression.literal_type = script::Type::String;
    case_expression.text = case_value;
  }

  code->condition.children.push_back(std::move(case_expression));
  context_.usage.codes.push_back(code.get());
  return code;
}

void ScriptBuilder::remap(script::Expression& expression, const Scope& scope) const {
  for (auto& child : expression.children) remap(child, scope);
  if (expression.operation != script::Operation::Variable) return;

  if (!expression.text.empty() && expression.text[0] == '@') fail(expression.location, at_message);

  const std::string original = expression.text;
  std::string resolved = scope.value("{" + original + "}");
  if (is_key(resolved)) {
    expression.text = strip_braces(resolved);
    return;
  }

  expression.operation = script::Operation::Literal;
  expression.text.clear();

  const char* resolved_end = resolved.data() + resolved.size();
  int64_t integer_value = 0;
  auto [parsed_end, error_code] = std::from_chars(resolved.data(), resolved_end, integer_value);
  const bool is_integer = !resolved.empty() && error_code == std::errc() && parsed_end == resolved_end;
  char* end = nullptr;
  double double_value = std::strtod(resolved.c_str(), &end);
  const bool is_float = !resolved.empty() && end == resolved_end;

  // 引数の型は呼び出し先のキーの型。分からなければ書き方から決める
  script::Type type = script::Type::Unknown;
  if (scope.signature) {
    auto found = scope.signature->keys.find(original);
    if (found != scope.signature->keys.end() && found->second.type) type = script_type_of(*found->second.type);
  }

  if (type == script::Type::Unknown) {
    if (resolved == "true" || resolved == "false") type = script::Type::Boolean;
    else if (is_integer) type = script::Type::Integer;
    else if (is_float) type = script::Type::Float;
    else type = script::Type::String;
  }

  expression.literal_type = type;
  switch (type) {
    case script::Type::Boolean: expression.boolean = resolved == "true" || resolved == "1"; break;
    case script::Type::Integer: expression.integer = integer_value; break;
    case script::Type::Float: expression.number = double_value; break;
    default: expression.text = resolved; break;
  }
}

script::Expression ScriptBuilder::operand(const std::string& raw, const Scope& scope, Location location) const {
  script::Expression expression;
  expression.location = location;
  expression.operation = script::Operation::Variable;

  if (is_key(raw)) {
    expression.text = strip_braces(raw);
    remap(expression, scope);
    return expression;
  }

  // リテラルの型の読み取りを remap に任せるため、仮の変数をリテラルに束縛する
  Scope literal_scope;
  expression.text = "\x01";
  literal_scope.arguments.emplace_back(expression.text, raw);
  remap(expression, literal_scope);
  return expression;
}

}  // namespace kodama::analyzer

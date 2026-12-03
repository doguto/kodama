#include "kodama/tree/loader.hpp"

#include <charconv>
#include <cstdlib>

#include "kodama/core/status.hpp"
#include "kodama/script/check.hpp"
#include "kodama/script/parser.hpp"

namespace kodama {

using xml::Element;

namespace {

struct ControlSpecification {
  Kind kind;

  // 整数パラメータの属性名（無ければ nullptr）
  const char* first_parameter;
  const char* second_parameter;

  bool first_required;
  int32_t first_default, second_default;

  // BT.CPP での属性名
  const char* first_alternative = nullptr;
};

const ControlSpecification* control(std::string_view tag) {
  static const std::pair<std::string_view, ControlSpecification> table[] = {
      {"Sequence", {Kind::Sequence, nullptr, nullptr, false, 0, 0}},
      {"SequenceWithMemory", {Kind::SequenceWithMemory, nullptr, nullptr, false, 0, 0}},
      {"ReactiveSequence", {Kind::ReactiveSequence, nullptr, nullptr, false, 0, 0}},
      {"Fallback", {Kind::Fallback, nullptr, nullptr, false, 0, 0}},
      {"ReactiveFallback", {Kind::ReactiveFallback, nullptr, nullptr, false, 0, 0}},
      {"Parallel", {Kind::Parallel, "success_count", "failure_count", false, 0, 0}},
      {"ParallelAll", {Kind::ParallelAll, "max_failures", nullptr, false, 1, 0}},
      {"Inverter", {Kind::Inverter, nullptr, nullptr, false, 0, 0}},
      {"ForceSuccess", {Kind::ForceSuccess, nullptr, nullptr, false, 0, 0}},
      {"ForceFailure", {Kind::ForceFailure, nullptr, nullptr, false, 0, 0}},
      {"Repeat", {Kind::Repeat, "cycles", nullptr, true, 0, 0, "num_cycles"}},
      {"Retry", {Kind::Retry, "attempts", nullptr, true, 0, 0, "num_attempts"}},
      {"RetryUntilSuccessful", {Kind::Retry, "attempts", nullptr, true, 0, 0, "num_attempts"}},
      {"Timeout", {Kind::Timeout, "milliseconds", nullptr, true, 0, 0, "msec"}},
      {"Delay", {Kind::Delay, "milliseconds", nullptr, true, 0, 0, "delay_msec"}},
      {"KeepRunningUntilFailure", {Kind::KeepRunningUntilFailure, nullptr, nullptr, false, 0, 0}},
  };

  for (auto& [tag_name, specification] : table)
    if (tag_name == tag) return &specification;

  return nullptr;
}

const std::map<std::string_view, script::Type, std::less<>> variable_types = {
    {"int", script::Type::Integer},
    {"float", script::Type::Float},
    {"bool", script::Type::Boolean},
    {"string", script::Type::String},
};

bool is_key(const std::string& raw) { return raw.size() >= 2 && raw.front() == '{' && raw.back() == '}'; }

std::string strip_braces(const std::string& raw) { return raw.substr(1, raw.size() - 2); }

}  // namespace

std::string Scope::resolve(const std::string& key) const {
  if (!key.empty() && key[0] == '@') return "{" + key.substr(1) + "}";

  for (auto& [argument_key, argument_value] : arguments)
    if (argument_key == key) return argument_value;

  if (autoremap && parent) return parent->resolve(key);

  return "{" + prefix + key + "}";
}

std::string Scope::value(const std::string& raw) const {
  if (is_key(raw)) return resolve(strip_braces(raw));
  return raw;
}

void Loader::fail(const Element& element, const std::string& message) const {
  throw Error(file_ + ":" + std::to_string(element.line) + ":" + std::to_string(element.column) + ": " + message);
}

const Element& Loader::tree(std::string_view id, const Element& at) const {
  for (auto& tree : root_.children)
    if (tree.name == "Tree" && *tree.attribute("id") == id) return tree;

  fail(at, "unknown tree '" + std::string(id) + "'");
}

std::shared_ptr<const TreeDefinition> Loader::build(const Element& tree) {
  TreeBuilder builder;
  Scope root;
  stack_.clear();
  expand(builder, tree, root, "");

  for (auto& variable : variables_) builder.add_variable(variable);

  std::shared_ptr<const TreeDefinition> definition;
  try {
    definition = builder.build();
  } catch (const Error& error) {
    fail(tree, error.what());
  }

  // 葉のポート由来の変数は型が未定のまま残し、Tree 生成時に確定させる
  script::Environment environment;
  for (auto& variable : variables_) environment[variable.name] = {variable.type, true};

  std::vector<const script::Code*> codes;
  for (auto& leaf : definition->leaves)
    if (leaf.code) codes.push_back(leaf.code.get());

  script::infer(codes, environment, false);
  return definition;
}

void Loader::add_variable(const Element& element) {
  VariableDeclaration variable;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "name") {
      variable.name = attribute_value;
    } else if (attribute_name == "type") {
      auto type = variable_types.find(attribute_value);
      if (type == variable_types.end()) fail(element, "<Variable> type must be int, float, bool or string");

      variable.type = type->second;
    } else if (attribute_name == "initial_value") {
      variable.initial_value = attribute_value;
      variable.has_initial_value = true;
    } else {
      fail(element, "<Variable> has no attribute '" + attribute_name + "'");
    }
  }

  // 各要素の解析で Error メッセージが出る可能性があるので、ここら辺は後に実行している
  if (variable.name.empty()) fail(element, "<Variable> requires 'name'");
  if (variable.type == script::Type::Unknown) fail(element, "<Variable> requires 'type'");
  if (!element.children.empty()) fail(element, "<Variable> must not have children");

  for (auto& other : variables_) {
    if (other.name == variable.name) fail(element, "duplicate <Variable " + variable.name + ">");
  }

  if (variable.has_initial_value) {
    const std::string& initial_text = variable.initial_value;
    const char* initial_end = initial_text.data() + initial_text.size();
    bool ok = true;

    if (variable.type == script::Type::Integer) {
      int64_t parsed;
      auto [parsed_end, error_code] = std::from_chars(initial_text.data(), initial_end, parsed);
      ok = error_code == std::errc() && parsed_end == initial_end;
    } else if (variable.type == script::Type::Float) {
      char* end = nullptr;
      std::strtod(initial_text.c_str(), &end);
      ok = !initial_text.empty() && end == initial_end;
    } else if (variable.type == script::Type::Boolean) {
      ok = initial_text == "true" || initial_text == "false";
    }

    if (!ok) {
      fail(
        element, "<Variable " + variable.name + "> initial_value '" + initial_text + "' is not a " + script::type_name(variable.type)
      );
    }
  }

  variables_.push_back(std::move(variable));
}

size_t Loader::tree_count() const {
  size_t count = 0;
  for (auto& tree : root_.children) count += tree.name == "Tree";
  return count;
}

std::vector<script::Location> Loader::locations(const Element& element, std::string_view key) const {
  std::vector<script::Location> out;
  if (auto* positions = element.positions_of(key))
    for (auto& position : *positions) out.push_back({position.line, position.column});
  return out;
}

void Loader::remap(script::Expression& expression, const Scope& scope) const {
  for (auto& child : expression.children) remap(child, scope);
  if (expression.operation != script::Operation::Variable) return;

  std::string resolved = scope.value("{" + expression.text + "}");
  if (is_key(resolved)) {
    expression.text = strip_braces(resolved);
    return;
  }

  expression.operation = script::Operation::Literal;
  expression.text.clear();

  const char* resolved_end = resolved.data() + resolved.size();
  int64_t integer_value;
  auto [parsed_end, error_code] = std::from_chars(resolved.data(), resolved_end, integer_value);
  char* end = nullptr;
  double double_value = std::strtod(resolved.c_str(), &end);

  if (resolved == "true" || resolved == "false") {
    expression.literal_type = script::Type::Boolean;
    expression.boolean = resolved == "true";
  } else if (!resolved.empty() && error_code == std::errc() && parsed_end == resolved_end) {
    expression.literal_type = script::Type::Integer;
    expression.integer = integer_value;
  } else if (!resolved.empty() && end == resolved_end) {
    expression.literal_type = script::Type::Float;
    expression.number = double_value;
  } else {
    expression.literal_type = script::Type::String;
    expression.text = resolved;
  }
}

std::shared_ptr<const script::Code> Loader::code(const Element& element, const char* key, bool condition, const Scope& scope) const {
  const std::string* source = element.attribute(key);
  if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");

  auto code = condition ? script::parse_condition(*source, file_, locations(element, key))
                        : script::parse_script(*source, file_, locations(element, key));

  if (condition) remap(code->condition, scope);

  for (auto& statement : code->statements) {
    remap(statement.value, scope);

    std::string resolved = scope.value("{" + statement.variable + "}");
    if (!is_key(resolved)) {
      throw Error(file_ + ":" + std::to_string(statement.location.line) + ":" + std::to_string(statement.location.column) +
                  ": cannot assign to '" + statement.variable + "': the SubTree argument is the literal '" + resolved + "'");
    }

    statement.variable = strip_braces(resolved);
  }

  return code;
}

script::Expression Loader::operand(const std::string& raw, const Scope& scope, script::Location location) const {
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

void Loader::switch_node(
    TreeBuilder& builder,
    const Element& element,
    const Scope& scope,
    const std::string& path,
    const std::string& name) {
  int expect = -1;
  if (element.name != "Switch") {
    std::string suffix = element.name.substr(6);
    const char* suffix_end = suffix.data() + suffix.size();
    auto [parsed_end, error_code] = std::from_chars(suffix.data(), suffix_end, expect);
    if (error_code != std::errc() || parsed_end != suffix_end || expect < 1) fail(element, "unknown element <" + element.name + ">");
  }

  const std::string* variable = element.attribute("variable");
  if (!variable) fail(element, "<" + element.name + "> requires 'variable'");

  std::vector<const std::string*> cases;
  for (int case_number = 1;; case_number++) {
    const std::string* case_value = element.attribute("case_" + std::to_string(case_number));
    if (!case_value) break;
    cases.push_back(case_value);
  }

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    bool ok = attribute_name == "name" || attribute_name == "variable";
    for (size_t case_index = 0; case_index < cases.size(); case_index++) ok |= attribute_name == "case_" + std::to_string(case_index + 1);
    if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }

  if (cases.empty()) fail(element, "<" + element.name + "> requires case_1");

  if (expect > 0 && (int)cases.size() != expect) {
    fail(element, "<" + element.name + "> requires case_1 .. case_" + std::to_string(expect));
  }

  if (element.children.size() != cases.size() + 1) {
    fail(element, "<" + element.name + "> needs " + std::to_string(cases.size() + 1) + " children (one per case and a default)");
  }

  std::vector<LeafSpecification> conditions;
  script::Location location{element.line, element.column};

  for (auto* case_value : cases) {
    auto code = std::make_shared<script::Code>();
    code->file = file_;
    code->is_condition = true;
    code->condition.operation = script::Operation::Equal;
    code->condition.location = location;
    code->condition.children.push_back(operand(*variable, scope, location));

    // BT.CPP と同じく "1" を string とも int とも比べられるよう、変数の型に合わせて読む
    script::Expression case_expression = operand(*case_value, scope, location);
    if (case_expression.operation == script::Operation::Literal) {
      case_expression.flexible = true;
      case_expression.literal_type = script::Type::String;
      case_expression.text = *case_value;
    }

    code->condition.children.push_back(std::move(case_expression));
    conditions.push_back(LeafSpecification{"Condition", {}, std::move(code)});
  }

  builder.begin_with_leaves(Kind::Switch, std::move(conditions), (int32_t)cases.size(), 0, name);
  for (auto& child : element.children) node(builder, child, scope, path);
  builder.end();
}

void Loader::only(const Element& element, std::initializer_list<std::string_view> keys) const {
  for (auto& [attribute_name, attribute_value] : element.attributes) {
    bool ok = attribute_name == "name";
    for (auto allowed : keys) ok |= attribute_name == allowed;
    if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
  }
}

int32_t Loader::integer(const Element& element, const std::string& key, const std::string& text) const {
  int32_t out = 0;
  const char* text_end = text.data() + text.size();
  auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, out);

  if (error_code != std::errc() || parsed_end != text_end) {
    fail(element, "<" + element.name + "> " + key + "=\"" + text + "\" is not an integer");
  }

  return out;
}

void Loader::expand(TreeBuilder& builder, const Element& tree, const Scope& scope, const std::string& path) {
  const std::string& id = *tree.attribute("id");

  for (auto& active : stack_)
    if (active == id) fail(tree, "recursive SubTree '" + id + "'");

  if (tree.children.size() != 1) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child");

  stack_.push_back(id);
  node(builder, tree.children[0], scope, path);
  stack_.pop_back();
}

void Loader::node(TreeBuilder& builder, const Element& element, const Scope& scope, const std::string& path) {
  const std::string* given_name = element.attribute("name");
  std::string name = path + (given_name ? *given_name : element.name);

  if (element.name == "SubTree") {
    const std::string* id = element.attribute("id");
    if (!id) fail(element, "<SubTree> requires 'id'");
    if (!element.children.empty()) fail(element, "<SubTree> must not have children");

    const std::string& call_name = given_name ? *given_name : *id;

    Scope inner;
    inner.parent = &scope;
    inner.prefix = scope.prefix + call_name + "#" + std::to_string(++calls_[*id]) + "/";

    for (auto& [attribute_name, attribute_value] : element.attributes) {
      if (attribute_name == "id" || attribute_name == "name") continue;

      if (attribute_name == "_autoremap") {
        if (attribute_value != "true" && attribute_value != "false") fail(element, "_autoremap must be true or false");
        inner.autoremap = attribute_value == "true";
        continue;
      }

      inner.arguments.emplace_back(attribute_name, scope.value(attribute_value));
    }

    expand(builder, tree(*id, element), inner, path + call_name + "/");
    return;
  }

  if (const ControlSpecification* specification = control(element.name)) {
    int32_t first_parameter = specification->first_default;
    int32_t second_parameter = specification->second_default;
    bool has_first = false;

    for (auto& [attribute_name, attribute_value] : element.attributes) {
      if (attribute_name == "name") continue;

      const bool is_first = specification->first_parameter &&
                            (attribute_name == specification->first_parameter ||
                             (specification->first_alternative && attribute_name == specification->first_alternative));
      const bool is_second = specification->second_parameter && attribute_name == specification->second_parameter;

      if (is_first) {
        first_parameter = integer(element, attribute_name, attribute_value);
        has_first = true;
      } else if (is_second) {
        second_parameter = integer(element, attribute_name, attribute_value);
      } else {
        fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
      }
    }

    if (specification->first_required && !has_first) {
      fail(element, "<" + element.name + "> requires '" + specification->first_parameter + "'");
    }

    const size_t child_count = element.children.size();
    if (is_decorator(specification->kind) && child_count != 1) fail(element, "<" + element.name + "> must have exactly one child");
    if (!is_decorator(specification->kind) && child_count == 0) fail(element, "<" + element.name + "> must have at least one child");

    builder.begin(specification->kind, first_parameter, second_parameter, name);
    for (auto& child : element.children) node(builder, child, scope, path);
    builder.end();
    return;
  }

  if (element.name.rfind("Switch", 0) == 0) {
    switch_node(builder, element, scope, path, name);
    return;
  }

  if (element.name == "Script" || element.name == "Condition") {
    const bool is_condition = element.name == "Condition";
    const char* key = is_condition ? "if" : "code";

    only(element, {key});
    if (!element.children.empty()) fail(element, "<" + element.name + "> must not have children");

    builder.leaf(LeafSpecification{element.name, {}, code(element, key, is_condition, scope)}, name);
    return;
  }

  if (element.name == "Precondition") {
    only(element, {"if", "else"});
    if (element.children.size() != 1) fail(element, "<Precondition> must have exactly one child");

    Status otherwise = Status::Failure;
    if (const std::string* else_value = element.attribute("else")) {
      if (*else_value == "Failure" || *else_value == "FAILURE") otherwise = Status::Failure;
      else if (*else_value == "Success" || *else_value == "SUCCESS") otherwise = Status::Success;
      else fail(element, "<Precondition> else must be Success or Failure");
    }

    builder.begin_precondition(LeafSpecification{"Condition", {}, code(element, "if", true, scope)}, otherwise, name);
    node(builder, element.children[0], scope, path);
    builder.end();
    return;
  }

  if (element.name == "Tree" || element.name == "Kodama" || element.name == "Variable") {
    fail(element, "<" + element.name + "> is not allowed here");
  }

  Attributes attributes;
  for (auto& [attribute_name, attribute_value] : element.attributes)
    if (attribute_name != "name") attributes.emplace_back(attribute_name, scope.value(attribute_value));

  // 子を持つ未知の要素は、登録された独自デコレータとして扱う
  if (!element.children.empty()) {
    if (element.children.size() != 1) fail(element, "<" + element.name + "> (a custom decorator) must have exactly one child");

    builder.begin_with_leaves(Kind::Decorator, {LeafSpecification{element.name, std::move(attributes), nullptr}}, 0, 0, name);
    node(builder, element.children[0], scope, path);
    builder.end();
    return;
  }

  builder.leaf(element.name, std::move(attributes), name);
}

}  // namespace kodama

#include "compiler/analyzer.hpp"

#include <charconv>
#include <cstdlib>
#include <functional>
#include <set>

#include "compiler/type_name.hpp"
#include "kodama/blackboard/blackboard.hpp"
#include "kodama/core/status.hpp"
#include "script/check.hpp"
#include "script/parser.hpp"
#include "script/program.hpp"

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

ir::Argument argument_of(const std::string& resolved) {
  if (is_key(resolved)) return {ir::Argument::Form::Key, strip_braces(resolved)};
  return {ir::Argument::Form::Literal, resolved};
}

script::Type script_type_of(const SlotType& type) { return script::type_of(script::slot_kind(type)); }

// スクリプトだけが使うキーの C++ の型
const SlotType& canonical_type(script::Type type) {
  switch (type) {
    case script::Type::Integer: return slot_type<int64_t>();
    case script::Type::Float: return slot_type<double>();
    case script::Type::Boolean: return slot_type<bool>();
    default: return slot_type<std::string>();
  }
}

// SubTree の呼び出しごとのキー解決
struct Scope {
  const Scope* parent = nullptr;

  // 呼び出しごとに非公開キーを分けるための接頭辞（根は空）
  std::string prefix;

  // 内側のキー -> 解決済みの値
  std::vector<std::pair<std::string, std::string>> arguments;

  bool autoremap = false;

  std::string resolve(const std::string& key) const {
    if (!key.empty() && key[0] == '@') return "{" + key.substr(1) + "}";

    for (auto& [argument_key, argument_value] : arguments)
      if (argument_key == key) return argument_value;

    if (autoremap && parent) return parent->resolve(key);

    return "{" + prefix + key + "}";
  }

  // "{key}" ならキーを解決、それ以外はリテラルのまま
  std::string value(const std::string& raw) const {
    if (is_key(raw)) return resolve(strip_braces(raw));
    return raw;
  }
};

// ポートが Blackboard のキーを使う箇所
struct KeyUse {
  std::string key;
  const SlotType* type;
  Location location;
};

class FileAnalyzer {
 public:
  FileAnalyzer(const Element& root, const std::string& file, const NodeCatalog& catalog, bool strict)
      : root_(root), file_(file), catalog_(catalog), strict_(strict) {}

  [[noreturn]] void fail(Location location, const std::string& message) const {
    throw Error(where(location) + ": " + message);
  }

  [[noreturn]] void fail(const Element& element, const std::string& message) const { fail(element.location, message); }

  std::string where(Location location) const {
    return file_ + ":" + std::to_string(location.line) + ":" + std::to_string(location.column);
  }

  const Element& tree(std::string_view id, const Element& at) const {
    for (auto& tree : root_.children)
      if (tree.name == "Tree" && *tree.attribute("id") == id) return tree;

    fail(at, "unknown tree '" + std::string(id) + "'");
  }

  size_t tree_count() const {
    size_t count = 0;
    for (auto& tree : root_.children) count += tree.name == "Tree";
    return count;
  }

  void add_variable(const Element& element);

  ir::Tree expand_tree(const Element& tree) {
    stack_.clear();
    calls_.clear();
    key_uses_.clear();
    codes_.clear();

    ir::Tree out;
    out.root = expand(tree, Scope{}, "");
    out.variables = variables_;
    return out;
  }

  void infer_types(ir::Tree& tree, const std::map<std::string, const SlotType*, std::less<>>& existing_keys, bool final) const;

 private:
  std::vector<Location> locations(const Element& element, std::string_view key) const {
    if (auto* positions = element.positions_of(key)) return *positions;
    return {};
  }

  // SubTree の引数に合わせて変数名を付け替える。リテラルが渡された変数は定数になる
  void remap(script::Expression& expression, const Scope& scope) const;

  std::shared_ptr<script::Code> code(const Element& element, const char* key, bool condition, const Scope& scope);

  // "{key}" なら変数、それ以外はリテラルの式
  script::Expression operand(const std::string& raw, const Scope& scope, Location location) const;

  // SwitchN も受け付ける
  std::unique_ptr<ir::Node> switch_node(const Element& element, const Scope& scope, const std::string& path, const std::string& name);

  ir::Ports ports(const Element& element, const NodeSchema* schema, const Scope& scope);

  void only(const Element& element, std::initializer_list<std::string_view> keys) const {
    for (auto& [attribute_name, attribute_value] : element.attributes) {
      bool ok = attribute_name == "name";
      for (auto allowed : keys) ok |= attribute_name == allowed;
      if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
    }
  }

  int32_t integer(const Element& element, const std::string& key, const std::string& text) const {
    int32_t out = 0;
    const char* text_end = text.data() + text.size();
    auto [parsed_end, error_code] = std::from_chars(text.data(), text_end, out);

    if (error_code != std::errc() || parsed_end != text_end) {
      fail(element, "<" + element.name + "> " + key + "=\"" + text + "\" is not an integer");
    }

    return out;
  }

  std::unique_ptr<ir::Node> expand(const Element& tree, const Scope& scope, const std::string& path);
  std::unique_ptr<ir::Node> node(const Element& element, const Scope& scope, const std::string& path);

  const Element& root_;
  const std::string& file_;
  const NodeCatalog& catalog_;
  bool strict_;

  // 再帰 SubTree の検出用
  std::vector<std::string> stack_;

  // Tree の id ごとの呼び出し回数。非公開キーの接頭辞に使う
  std::map<std::string, int> calls_;

  std::vector<ir::Variable> variables_;

  // 展開中のツリーのポートが使うキーと、スクリプト
  std::vector<KeyUse> key_uses_;
  std::vector<const script::Code*> codes_;

  // リテラルが読めるかを試すための置き場
  Blackboard scratch_;
};

void FileAnalyzer::add_variable(const Element& element) {
  ir::Variable variable;
  variable.location = element.location;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "name") {
      variable.name = attribute_value;
    } else if (attribute_name == "type") {
      auto type = variable_types.find(attribute_value);
      if (type == variable_types.end()) fail(element, "<Variable> type must be int, float, bool or string");

      variable.type = type->second;
    } else if (attribute_name == "initial_value") {
      variable.initial_value = attribute_value;
    } else {
      fail(element, "<Variable> has no attribute '" + attribute_name + "'");
    }
  }

  if (variable.name.empty()) fail(element, "<Variable> requires 'name'");
  if (variable.type == script::Type::Unknown) fail(element, "<Variable> requires 'type'");
  if (!element.children.empty()) fail(element, "<Variable> must not have children");

  for (auto& other : variables_) {
    if (other.name == variable.name) fail(element, "duplicate <Variable " + variable.name + ">");
  }

  if (variable.initial_value) {
    SlotBase* slot = scratch_.anonymous(canonical_type(variable.type));
    if (!slot->type->parse(*slot, *variable.initial_value) ||
        (variable.type == script::Type::Boolean && *variable.initial_value != "true" && *variable.initial_value != "false")) {
      fail(
          element,
          "<Variable " + variable.name + "> initial_value '" + *variable.initial_value + "' is not a " + script::type_name(variable.type));
    }
  }

  variables_.push_back(std::move(variable));
}

void FileAnalyzer::remap(script::Expression& expression, const Scope& scope) const {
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

std::shared_ptr<script::Code> FileAnalyzer::code(const Element& element, const char* key, bool condition, const Scope& scope) {
  const std::string* source = element.attribute(key);
  if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");

  auto code = condition ? script::parse_condition(*source, file_, locations(element, key))
                        : script::parse_script(*source, file_, locations(element, key));

  if (condition) remap(code->condition, scope);

  for (auto& statement : code->statements) {
    remap(statement.value, scope);

    std::string resolved = scope.value("{" + statement.variable + "}");
    if (!is_key(resolved)) {
      fail(
          statement.location,
          "cannot assign to '" + statement.variable + "': the SubTree argument is the literal '" + resolved + "'");
    }

    statement.variable = strip_braces(resolved);
  }

  codes_.push_back(code.get());
  return code;
}

script::Expression FileAnalyzer::operand(const std::string& raw, const Scope& scope, Location location) const {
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

std::unique_ptr<ir::Node> FileAnalyzer::switch_node(
    const Element& element, const Scope& scope, const std::string& path, const std::string& name) {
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

  auto out = std::make_unique<ir::Control>();
  out->name = name;
  out->location = element.location;
  out->kind = Kind::Switch;
  out->parameter = (int32_t)cases.size();

  for (auto* case_value : cases) {
    auto code = std::make_shared<script::Code>();
    code->file = file_;
    code->is_condition = true;
    code->condition.operation = script::Operation::Equal;
    code->condition.location = element.location;
    code->condition.children.push_back(operand(*variable, scope, element.location));

    // BT.CPP と同じく "1" を string とも int とも比べられるよう、変数の型に合わせて読む
    script::Expression case_expression = operand(*case_value, scope, element.location);
    if (case_expression.operation == script::Operation::Literal) {
      case_expression.flexible = true;
      case_expression.literal_type = script::Type::String;
      case_expression.text = *case_value;
    }

    code->condition.children.push_back(std::move(case_expression));
    codes_.push_back(code.get());
    out->cases.push_back(std::move(code));
  }

  for (auto& child : element.children) out->children.push_back(node(child, scope, path));
  return out;
}

ir::Ports FileAnalyzer::ports(const Element& element, const NodeSchema* schema, const Scope& scope) {
  ir::Ports out;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "name") continue;

    ir::Argument argument = argument_of(scope.value(attribute_value));

    if (schema) {
      const NodeSchema::Port* port = schema->port(attribute_name);
      if (!port) fail(element, "<" + element.name + "> has no port '" + attribute_name + "'");

      const std::string description = "port '" + attribute_name + "' of <" + element.name + ">";

      if (argument.form == ir::Argument::Form::Key) {
        key_uses_.push_back({argument.text, port->type, element.location});
      } else if (port->output) {
        fail(element, description + " is an output and needs a {key}");
      } else if (!port->type->parse) {
        fail(element, description + " is " + type_name(*port->type) + ", which cannot be written as a literal");
      } else {
        SlotBase* slot = scratch_.anonymous(*port->type);
        if (!port->type->parse(*slot, argument.text)) {
          fail(element, description + ": cannot read '" + argument.text + "' as " + type_name(*port->type));
        }
      }
    }

    out.emplace_back(attribute_name, std::move(argument));
  }

  if (schema) {
    for (auto& port : schema->ports) {
      if (port.has_default || element.attribute(port.name)) continue;
      fail(element, "<" + element.name + "> requires port '" + port.name + "'");
    }
  }

  return out;
}

std::unique_ptr<ir::Node> FileAnalyzer::expand(const Element& tree, const Scope& scope, const std::string& path) {
  const std::string& id = *tree.attribute("id");

  for (auto& active : stack_)
    if (active == id) fail(tree, "recursive SubTree '" + id + "'");

  if (tree.children.size() != 1) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child");

  stack_.push_back(id);
  auto out = node(tree.children[0], scope, path);
  stack_.pop_back();
  return out;
}

std::unique_ptr<ir::Node> FileAnalyzer::node(const Element& element, const Scope& scope, const std::string& path) {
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

    return expand(tree(*id, element), inner, path + call_name + "/");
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

    if (is_decorator(specification->kind)) {
      if (element.children.size() != 1) fail(element, "<" + element.name + "> must have exactly one child");

      auto out = std::make_unique<ir::Decorator>();
      out->name = name;
      out->location = element.location;
      out->kind = specification->kind;
      out->parameter = first_parameter;
      out->second_parameter = second_parameter;
      out->child = node(element.children[0], scope, path);
      return out;
    }

    if (element.children.empty()) fail(element, "<" + element.name + "> must have at least one child");

    auto out = std::make_unique<ir::Control>();
    out->name = name;
    out->location = element.location;
    out->kind = specification->kind;
    out->parameter = first_parameter;
    out->second_parameter = second_parameter;
    for (auto& child : element.children) out->children.push_back(node(child, scope, path));
    return out;
  }

  if (element.name.rfind("Switch", 0) == 0) return switch_node(element, scope, path, name);

  if (element.name == "Script" || element.name == "Condition") {
    const bool is_condition = element.name == "Condition";
    const char* key = is_condition ? "if" : "code";

    only(element, {key});
    if (!element.children.empty()) fail(element, "<" + element.name + "> must not have children");

    auto out = std::make_unique<ir::Script>();
    out->name = name;
    out->location = element.location;
    out->code = code(element, key, is_condition, scope);
    return out;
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

    auto out = std::make_unique<ir::Decorator>();
    out->name = name;
    out->location = element.location;
    out->kind = Kind::Precondition;
    out->second_parameter = static_cast<int32_t>(otherwise);
    out->condition = code(element, "if", true, scope);
    out->child = node(element.children[0], scope, path);
    return out;
  }

  if (element.name == "Tree" || element.name == "Kodama" || element.name == "Variable") {
    fail(element, "<" + element.name + "> is not allowed here");
  }

  const NodeSchema* schema = catalog_.find(element.name);
  if (!schema && strict_) fail(element, "unknown node type '" + element.name + "'");

  // 子を持つ要素は、登録された独自デコレータ
  if (!element.children.empty()) {
    if (element.children.size() != 1) fail(element, "<" + element.name + "> (a custom decorator) must have exactly one child");
    if (schema && !schema->decorator) fail(element, "'" + element.name + "' is a leaf and cannot have a child");

    auto out = std::make_unique<ir::Decorator>();
    out->name = name;
    out->location = element.location;
    out->kind = Kind::CustomDecorator;
    out->type = element.name;
    out->ports = ports(element, schema, scope);
    out->child = node(element.children[0], scope, path);
    return out;
  }

  if (schema && schema->decorator) fail(element, "'" + element.name + "' is a decorator and needs exactly one child");

  auto out = std::make_unique<ir::Action>();
  out->name = name;
  out->location = element.location;
  out->type = element.name;
  out->ports = ports(element, schema, scope);
  return out;
}

void FileAnalyzer::infer_types(ir::Tree& tree, const std::map<std::string, const SlotType*, std::less<>>& existing_keys, bool final) const {
  // キーの C++ の型と、それを決めた場所
  struct Known {
    const SlotType* type;
    std::string source;
  };
  std::map<std::string, Known, std::less<>> known;

  auto existing = [&](const std::string& key) {
    if (known.count(key)) return;
    auto found = existing_keys.find(key);
    if (found != existing_keys.end()) known[key] = {found->second, "the blackboard"};
  };

  for (auto& use : key_uses_) {
    existing(use.key);

    auto found = known.find(use.key);
    if (found == known.end()) {
      known[use.key] = {use.type, where(use.location)};
      continue;
    }

    if (*found->second.type->type != *use.type->type) {
      fail(
          use.location,
          "'" + use.key + "' is " + type_name(*use.type) + " here, but " + type_name(*found->second.type) + " in " + found->second.source);
    }
  }

  script::Environment environment;

  for (auto& variable : tree.variables) {
    existing(variable.name);

    auto found = known.find(variable.name);
    if (found != known.end() && script_type_of(*found->second.type) != variable.type) {
      fail(
          variable.location,
          "<Variable " + variable.name + "> is declared " + script::type_name(variable.type) + ", but it is " +
              type_name(*found->second.type) + " in " + found->second.source);
    }

    environment[variable.name] = {variable.type, true};
  }

  for (auto* code : codes_) {
    std::function<void(const script::Expression&)> walk;
    auto check = [&](const std::string& name, Location location) {
      existing(name);

      auto found = known.find(name);
      if (found == known.end()) return;

      script::Type type = script_type_of(*found->second.type);
      if (type == script::Type::Unknown) {
        fail(location, "'" + name + "' is " + type_name(*found->second.type) + ", which scripts cannot use");
      }
      environment[name] = {type, true};
    };

    walk = [&](const script::Expression& expression) {
      if (expression.operation == script::Operation::Variable) check(expression.text, expression.location);
      for (auto& child : expression.children) walk(child);
    };

    if (code->is_condition) walk(code->condition);
    for (auto& statement : code->statements) {
      check(statement.variable, statement.location);
      walk(statement.value);
    }
  }

  script::infer(codes_, environment, final);

  for (auto& [key, entry] : known) tree.keys[key] = entry.type;
  for (auto& [name, variable] : environment) {
    if (!tree.keys.count(name) && variable.type != script::Type::Unknown) tree.keys[name] = &canonical_type(variable.type);
  }

  tree.environment = std::move(environment);
}

}  // namespace

ir::Module Analyzer::analyze(const Element& root, const std::string& file, std::string_view entry) {
  FileAnalyzer analyzer(root, file, catalog_, options_.strict);
  if (root.name != "Kodama") analyzer.fail(root, "root element must be <Kodama>");

  for (auto& child : root.children) {
    if (child.name == "Variable") {
      analyzer.add_variable(child);
      continue;
    }

    if (child.name != "Tree") analyzer.fail(child, "expected <Tree> or <Variable>, got <" + child.name + ">");

    const std::string* id = child.attribute("id");
    if (!id || id->empty()) analyzer.fail(child, "<Tree> requires 'id'");

    for (auto& [attribute_name, attribute_value] : child.attributes) {
      if (attribute_name != "id") analyzer.fail(child, "<Tree> has no attribute '" + attribute_name + "'");
    }

    for (auto& other : root.children) {
      if (&other == &child) break;
      if (other.name == "Tree" && *other.attribute("id") == *id) analyzer.fail(child, "duplicate tree '" + *id + "'");
    }
  }

  if (analyzer.tree_count() == 0) analyzer.fail(root, "no <Tree> defined");

  ir::Module module;
  module.file = file;

  for (auto& [attribute_name, attribute_value] : root.attributes) {
    if (attribute_name == "main") module.main = attribute_value;
    else analyzer.fail(root, "<Kodama> has no attribute '" + attribute_name + "'");
  }

  if (module.main.empty()) {
    if (analyzer.tree_count() > 1) analyzer.fail(root, "<Kodama> requires 'main' when it has several trees");

    for (auto& tree : root.children) {
      if (tree.name == "Tree") module.main = *tree.attribute("id");
    }
  }

  // main が存在しない id ならここでエラーにする
  analyzer.tree(module.main, root);

  const std::string entry_id = entry.empty() ? module.main : std::string(entry);
  analyzer.tree(entry_id, root);

  for (auto& tree : root.children) {
    if (tree.name != "Tree") continue;

    const std::string& id = *tree.attribute("id");
    ir::Tree expanded = analyzer.expand_tree(tree);

    // 入口でないツリーは SubTree として呼ばれる前提なので、型の決まらない変数を許す
    analyzer.infer_types(expanded, existing_keys_, options_.strict && id == entry_id);
    module.trees.emplace(id, std::move(expanded));
  }

  module.main = entry_id;
  return module;
}

}  // namespace kodama

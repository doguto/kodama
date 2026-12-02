#include "kodama/tree/tree_file.hpp"

#include <charconv>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "kodama/core/status.hpp"
#include "kodama/script/check.hpp"
#include "kodama/script/parser.hpp"
#include "kodama/tree/builder.hpp"
#include "kodama/xml/xml.hpp"

namespace kodama {

namespace {

using xml::Element;

struct ControlSpecification {
  Kind kind;
  const char* first_parameter;  // 整数パラメータの属性名（無ければ nullptr）
  const char* second_parameter;
  bool first_required;
  int32_t first_default, second_default;
  const char* first_alternative = nullptr;  // BT.CPP での属性名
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

// SubTree の呼び出しごとのキー解決
struct Scope {
  const Scope* parent = nullptr;
  std::string prefix;                                         // 非公開キーの接頭辞（根は空）
  std::vector<std::pair<std::string, std::string>> arguments;      // 内側のキー -> 解決済みの値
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
    if (raw.size() >= 2 && raw.front() == '{' && raw.back() == '}') return resolve(raw.substr(1, raw.size() - 2));
    return raw;
  }
};

class Loader {
 public:
  Loader(const Element& root, const std::string& file) : root_(root), file_(file) {}

  [[noreturn]] void fail(const Element& element, const std::string& message) const {
    throw Error(file_ + ":" + std::to_string(element.line) + ":" + std::to_string(element.column) + ": " + message);
  }

  const Element& tree(std::string_view id, const Element& at) const {
    for (auto& tree : root_.children)
      if (tree.name == "Tree" && *tree.attribute("id") == id) return tree;
    fail(at, "unknown tree '" + std::string(id) + "'");
  }

  std::shared_ptr<const TreeDefinition> build(const Element& tree) {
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
    // 読み込み時の意味解析。葉のポート由来の変数は型が未定のまま残し、Tree 生成時に確定させる
    script::Environment environment;
    for (auto& variable : variables_) environment[variable.name] = {variable.type, true};
    std::vector<const script::Code*> codes;
    for (auto& leaf : definition->leaves)
      if (leaf.code) codes.push_back(leaf.code.get());
    script::infer(codes, environment, false);
    return definition;
  }

  void add_variable(const Element& element) {
    VariableDeclaration variable;
    for (auto& [attribute_name, attribute_value] : element.attributes) {
      if (attribute_name == "name") variable.name = attribute_value;
      else if (attribute_name == "type") {
        if (attribute_value == "int") variable.type = script::Type::Integer;
        else if (attribute_value == "double") variable.type = script::Type::Double;
        else if (attribute_value == "bool") variable.type = script::Type::Boolean;
        else if (attribute_value == "string") variable.type = script::Type::String;
        else fail(element, "<Variable> type must be int, double, bool or string");
      } else if (attribute_name == "initial_value") {
        variable.initial_value = attribute_value;
        variable.has_initial_value = true;
      } else {
        fail(element, "<Variable> has no attribute '" + attribute_name + "'");
      }
    }
    if (variable.name.empty()) fail(element, "<Variable> requires 'name'");
    if (variable.type == script::Type::Unknown) fail(element, "<Variable> requires 'type'");
    if (!element.children.empty()) fail(element, "<Variable> must not have children");
    for (auto& other : variables_)
      if (other.name == variable.name) fail(element, "duplicate <Variable " + variable.name + ">");
    if (variable.has_initial_value) {
      bool ok = true;
      const std::string& initial_text = variable.initial_value;
      if (variable.type == script::Type::Integer) {
        int64_t parsed;
        auto [parsed_end, error_code] = std::from_chars(initial_text.data(), initial_text.data() + initial_text.size(), parsed);
        ok = error_code == std::errc() && parsed_end == initial_text.data() + initial_text.size();
      } else if (variable.type == script::Type::Double) {
        char* end = nullptr;
        std::strtod(initial_text.c_str(), &end);
        ok = !initial_text.empty() && end == initial_text.c_str() + initial_text.size();
      } else if (variable.type == script::Type::Boolean) {
        ok = initial_text == "true" || initial_text == "false";
      }
      if (!ok) fail(element, "<Variable " + variable.name + "> initial_value '" + initial_text + "' is not a " + script::type_name(variable.type));
    }
    variables_.push_back(std::move(variable));
  }

 private:
  std::vector<script::Location> locations(const Element& element, std::string_view key) const {
    std::vector<script::Location> out;
    if (auto* positions = element.positions_of(key))
      for (auto& position : *positions) out.push_back({position.line, position.column});
    return out;
  }

  // SubTree の引数に合わせて変数名を付け替える。リテラルが渡された変数は定数になる
  void remap(script::Expression& expression, const Scope& scope) const {
    for (auto& child : expression.children) remap(child, scope);
    if (expression.operation != script::Operation::Variable) return;
    std::string resolved = scope.value("{" + expression.text + "}");
    if (resolved.size() >= 2 && resolved.front() == '{' && resolved.back() == '}') {
      expression.text = resolved.substr(1, resolved.size() - 2);
      return;
    }
    expression.operation = script::Operation::Literal;
    expression.text.clear();
    int64_t integer_value;
    auto [parsed_end, error_code] = std::from_chars(resolved.data(), resolved.data() + resolved.size(), integer_value);
    char* end = nullptr;
    double double_value = std::strtod(resolved.c_str(), &end);
    if (resolved == "true" || resolved == "false") {
      expression.literal_type = script::Type::Boolean;
      expression.boolean = resolved == "true";
    } else if (!resolved.empty() && error_code == std::errc() && parsed_end == resolved.data() + resolved.size()) {
      expression.literal_type = script::Type::Integer;
      expression.integer = integer_value;
    } else if (!resolved.empty() && end == resolved.c_str() + resolved.size()) {
      expression.literal_type = script::Type::Double;
      expression.number = double_value;
    } else {
      expression.literal_type = script::Type::String;
      expression.text = resolved;
    }
  }

  std::shared_ptr<const script::Code> code(const Element& element, const char* key, bool condition, const Scope& scope) const {
    const std::string* source = element.attribute(key);
    if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");
    auto code = condition ? script::parse_condition(*source, file_, locations(element, key)) : script::parse_script(*source, file_, locations(element, key));
    if (condition) remap(code->condition, scope);
    for (auto& statement : code->statements) {
      remap(statement.value, scope);
      std::string resolved = scope.value("{" + statement.variable + "}");
      if (resolved.size() < 2 || resolved.front() != '{' || resolved.back() != '}')
        throw Error(file_ + ":" + std::to_string(statement.location.line) + ":" + std::to_string(statement.location.column) + ": cannot assign to '" +
                    statement.variable + "': the SubTree argument is the literal '" + resolved + "'");
      statement.variable = resolved.substr(1, resolved.size() - 2);
    }
    return code;
  }

  // "{key}" なら変数、それ以外はリテラルの式（SubTree の付け替え込み）
  script::Expression operand(const std::string& raw, const Scope& scope, script::Location location) const {
    script::Expression expression;
    expression.location = location;
    if (raw.size() >= 2 && raw.front() == '{' && raw.back() == '}') {
      expression.operation = script::Operation::Variable;
      expression.text = raw.substr(1, raw.size() - 2);
    } else {
      expression.operation = script::Operation::Variable;
      expression.text = "\x01";  // remap でリテラルにする
    }
    Scope literal_scope;
    if (expression.text == "\x01") {
      literal_scope.arguments.emplace_back(expression.text, raw);
      remap(expression, literal_scope);
    } else {
      remap(expression, scope);
    }
    return expression;
  }

  // <Switch variable="{x}" case_1="a" case_2="b"> 子は case の数 + default。SwitchN も受け付ける
  void switch_node(TreeBuilder& builder, const Element& element, const Scope& scope, const std::string& path, const std::string& name) {
    int expect = -1;
    if (element.name != "Switch") {
      std::string suffix = element.name.substr(6);
      auto [parsed_end, error_code] = std::from_chars(suffix.data(), suffix.data() + suffix.size(), expect);
      if (error_code != std::errc() || parsed_end != suffix.data() + suffix.size() || expect < 1) fail(element, "unknown element <" + element.name + ">");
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
    if (expect > 0 && (int)cases.size() != expect)
      fail(element, "<" + element.name + "> requires case_1 .. case_" + std::to_string(expect));
    if (element.children.size() != cases.size() + 1)
      fail(element, "<" + element.name + "> needs " + std::to_string(cases.size() + 1) + " children (one per case and a default)");
    std::vector<LeafSpecification> conditions;
    script::Location location{element.line, element.column};
    for (auto* case_value : cases) {
      auto code = std::make_shared<script::Code>();
      code->file = file_;
      code->is_condition = true;
      code->condition.operation = script::Operation::Equal;
      code->condition.location = location;
      code->condition.children.push_back(operand(*variable, scope, location));
      script::Expression case_expression = operand(*case_value, scope, location);
      if (case_expression.operation == script::Operation::Literal) {  // 変数の型に合わせて読む（BT.CPP と同じく "1" は string とも int とも比べられる）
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

  void only(const Element& element, std::initializer_list<std::string_view> keys) const {
    for (auto& [attribute_name, attribute_value] : element.attributes) {
      bool ok = attribute_name == "name";
      for (auto allowed : keys) ok |= attribute_name == allowed;
      if (!ok) fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
    }
  }

  int32_t integer(const Element& element, const std::string& key, const std::string& text) const {
    int32_t out = 0;
    auto [parsed_end, error_code] = std::from_chars(text.data(), text.data() + text.size(), out);
    if (error_code != std::errc() || parsed_end != text.data() + text.size())
      fail(element, "<" + element.name + "> " + key + "=\"" + text + "\" is not an integer");
    return out;
  }

  // Tree 要素の中身（ちょうど1つの子）を展開する
  void expand(TreeBuilder& builder, const Element& tree, const Scope& scope, const std::string& path) {
    const std::string& id = *tree.attribute("id");
    for (auto& active : stack_)
      if (active == id) fail(tree, "recursive SubTree '" + id + "'");
    if (tree.children.size() != 1) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child");
    stack_.push_back(id);
    node(builder, tree.children[0], scope, path);
    stack_.pop_back();
  }

  void node(TreeBuilder& builder, const Element& element, const Scope& scope, const std::string& path) {
    const std::string* given_name = element.attribute("name");
    std::string name = path + (given_name ? *given_name : element.name);

    if (element.name == "SubTree") {
      const std::string* id = element.attribute("id");
      if (!id) fail(element, "<SubTree> requires 'id'");
      if (!element.children.empty()) fail(element, "<SubTree> must not have children");
      Scope inner;
      inner.parent = &scope;
      inner.prefix = scope.prefix + (given_name ? *given_name : *id) + "#" + std::to_string(++calls_[*id]) + "/";
      for (auto& [attribute_name, attribute_value] : element.attributes) {
        if (attribute_name == "id" || attribute_name == "name") continue;
        if (attribute_name == "_autoremap") {
          if (attribute_value != "true" && attribute_value != "false") fail(element, "_autoremap must be true or false");
          inner.autoremap = attribute_value == "true";
          continue;
        }
        inner.arguments.emplace_back(attribute_name, scope.value(attribute_value));
      }
      expand(builder, tree(*id, element), inner, path + (given_name ? *given_name : *id) + "/");
      return;
    }

    if (const ControlSpecification* control_specification = control(element.name)) {
      int32_t first_parameter = control_specification->first_default, second_parameter = control_specification->second_default;
      bool has_first = false;
      for (auto& [attribute_name, attribute_value] : element.attributes) {
        if (attribute_name == "name") continue;
        if (control_specification->first_parameter && (attribute_name == control_specification->first_parameter || (control_specification->first_alternative && attribute_name == control_specification->first_alternative))) {
          first_parameter = integer(element, attribute_name, attribute_value);
          has_first = true;
        } else if (control_specification->second_parameter && attribute_name == control_specification->second_parameter) {
          second_parameter = integer(element, attribute_name, attribute_value);
        } else {
          fail(element, "<" + element.name + "> has no attribute '" + attribute_name + "'");
        }
      }
      if (control_specification->first_required && !has_first) fail(element, "<" + element.name + "> requires '" + control_specification->first_parameter + "'");
      size_t child_count = element.children.size();
      if (is_decorator(control_specification->kind) && child_count != 1) fail(element, "<" + element.name + "> must have exactly one child");
      if (!is_decorator(control_specification->kind) && child_count == 0) fail(element, "<" + element.name + "> must have at least one child");
      builder.begin(control_specification->kind, first_parameter, second_parameter, name);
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
      only(element, {is_condition ? "if" : "code"});
      if (!element.children.empty()) fail(element, "<" + element.name + "> must not have children");
      builder.leaf(LeafSpecification{element.name, {}, code(element, is_condition ? "if" : "code", is_condition, scope)}, name);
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

    if (element.name == "Tree" || element.name == "kodama" || element.name == "Variable") fail(element, "<" + element.name + "> is not allowed here");
    Attributes attributes;
    for (auto& [attribute_name, attribute_value] : element.attributes)
      if (attribute_name != "name") attributes.emplace_back(attribute_name, scope.value(attribute_value));
    if (!element.children.empty()) {  // 子を持つ未知の要素は、登録された独自デコレータ
      if (element.children.size() != 1) fail(element, "<" + element.name + "> (a custom decorator) must have exactly one child");
      builder.begin_with_leaves(Kind::Decorator, {LeafSpecification{element.name, std::move(attributes), nullptr}}, 0, 0, name);
      node(builder, element.children[0], scope, path);
      builder.end();
      return;
    }
    builder.leaf(element.name, std::move(attributes), name);
  }

  const Element& root_;
  const std::string& file_;
  std::vector<std::string> stack_;
  std::map<std::string, int> calls_;
  std::vector<VariableDeclaration> variables_;
 public:
  size_t tree_count() const {
    size_t count = 0;
    for (auto& tree : root_.children) count += tree.name == "Tree";
    return count;
  }
};

}  // namespace

TreeFile TreeFile::parse(std::string_view text, const std::string& filename) {
  Element root = xml::parse(text, filename);
  Loader loader(root, filename);
  if (root.name != "kodama") loader.fail(root, "root element must be <kodama>");
  for (auto& tree : root.children) {
    if (tree.name == "Variable") {
      loader.add_variable(tree);
      continue;
    }
    if (tree.name != "Tree") loader.fail(tree, "expected <Tree> or <Variable>, got <" + tree.name + ">");
    const std::string* id = tree.attribute("id");
    if (!id || id->empty()) loader.fail(tree, "<Tree> requires 'id'");
    for (auto& [attribute_name, attribute_value] : tree.attributes)
      if (attribute_name != "id") loader.fail(tree, "<Tree> has no attribute '" + attribute_name + "'");
    for (auto& other : root.children)
      if (&other != &tree && other.name == "Tree" && other.attribute("id") && *other.attribute("id") == *id && &other < &tree) loader.fail(tree, "duplicate tree '" + *id + "'");
  }
  if (loader.tree_count() == 0) loader.fail(root, "no <Tree> defined");

  TreeFile file;
  for (auto& [attribute_name, attribute_value] : root.attributes) {
    if (attribute_name == "main") file.main_ = attribute_value;
    else loader.fail(root, "<kodama> has no attribute '" + attribute_name + "'");
  }
  if (file.main_.empty()) {
    if (loader.tree_count() > 1) loader.fail(root, "<kodama> requires 'main' when it has several trees");
    for (auto& tree : root.children)
      if (tree.name == "Tree") file.main_ = *tree.attribute("id");
  }
  loader.tree(file.main_, root);
  for (auto& tree : root.children)
    if (tree.name == "Tree") file.trees_.emplace(*tree.attribute("id"), loader.build(tree));
  return file;
}

TreeFile TreeFile::load(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw Error(path + ": cannot open");
  std::stringstream stream;
  stream << in.rdbuf();
  return parse(stream.str(), path);
}

std::shared_ptr<const TreeDefinition> TreeFile::get(std::string_view id) const {
  auto found = trees_.find(id);
  if (found == trees_.end()) throw Error("unknown tree '" + std::string(id) + "'");
  return found->second;
}

std::vector<std::string> TreeFile::ids() const {
  std::vector<std::string> out;
  for (auto& [id, tree] : trees_) out.push_back(id);
  return out;
}

}  // namespace kodama

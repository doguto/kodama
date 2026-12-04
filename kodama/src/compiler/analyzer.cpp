#include "compiler/analyzer.hpp"

#include <algorithm>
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

  // 展開中のツリーのシグネチャ。リテラルの引数をキーの型で読むのに使う
  const ir::Signature* signature = nullptr;

  std::string resolve(const std::string& key) const {
    if (!key.empty() && key[0] == '@') return "{" + key.substr(1) + "}";

    for (auto& [argument_key, argument_value] : arguments)
      if (argument_key == key) return argument_value;

    // BT.CPP と同じく、_ で始まるキーは _autoremap でもつながない
    if (autoremap && parent && (key.empty() || key[0] != '_')) return parent->resolve(key);

    return "{" + prefix + key + "}";
  }

  // "{key}" ならキーを解決、それ以外はリテラルのまま
  std::string value(const std::string& raw) const {
    if (is_key(raw)) return resolve(strip_braces(raw));
    return raw;
  }
};

// ポートか SubTree の引数が、C++ の型の決まったキーを使う箇所。型が nullptr なら未登録の種別のポート
struct KeyUse {
  std::string key;
  const SlotType* type;
  Location location;
};

// SubTree の引数が、スクリプトの型だけが決まったキーを使う箇所
struct ScriptUse {
  std::string key;
  script::Type type;
  Location location;
};

struct TreeParts {
  std::vector<const Element*> variables;
  const Element* body = nullptr;
};

bool compatible(const ir::Signature::Key& left, const ir::Signature::Key& right) {
  if (!left.type || !right.type) return true;
  if (left.exact && right.exact) return *left.type->type == *right.type->type;
  return script_type_of(*left.type) == script_type_of(*right.type);
}

std::string describe(const ir::Signature::Key& key) {
  if (key.exact) return type_name(*key.type);
  return script::type_name(script_type_of(*key.type));
}

const std::string at_message = "'@' can only be used in SubTree arguments";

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

  // 呼び出し先から順に、ツリーを1本ずつ単体で解析する
  void analyze_trees() {
    std::vector<std::string> stack;
    for (auto& tree : root_.children)
      if (tree.name == "Tree") visit(tree, stack);
  }

  // existing_keys を渡すと入口として扱い、根に求めるキーと Blackboard にすでにあるキーを照らし合わせる
  ir::Tree expand_tree(const Element& tree, const ir::KeyTypeTable* existing_keys);

 private:
  struct TreeInfo {
    ir::Signature signature;
    std::vector<ir::Variable> variables;
  };

  void visit(const Element& tree, std::vector<std::string>& stack);

  void collect_calls(const Element& element, std::vector<const Element*>& calls) const {
    for (auto& child : element.children) {
      if (child.name == "SubTree") calls.push_back(&child);
      collect_calls(child, calls);
    }
  }

  TreeParts parts(const Element& tree) const;
  TreeInfo analyze_tree(const Element& tree);
  void add_variable(const Element& element);
  ir::Signature signature(bool final) const;

  void check_call(const Element& element, const std::string& id, const ir::Signature& callee);
  void add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location);

  // 呼び出し先のキーと変数を、展開後の名前で集める
  void map_keys(const Scope& scope, const TreeInfo& callee);

  void reset() {
    variables_.clear();
    key_uses_.clear();
    script_uses_.clear();
    written_.clear();
    codes_.clear();
    root_keys_.clear();
    calls_.clear();
    expanded_keys_.clear();
    expanded_variables_.clear();
  }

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

  std::unique_ptr<ir::Node> node(const Element& element, const Scope& scope, const std::string& path);

  const Element& root_;
  const std::string& file_;
  const NodeCatalog& catalog_;
  bool strict_;

  // 解析済みのツリー
  std::map<std::string, TreeInfo, std::less<>> trees_;

  // false なら単体の解析で、SubTree は展開せずに引数だけを検査する
  bool expanding_ = false;

  // 解析中のツリー
  std::vector<ir::Variable> variables_;
  std::vector<KeyUse> key_uses_;
  std::vector<ScriptUse> script_uses_;
  std::set<std::string, std::less<>> written_;
  std::vector<const script::Code*> codes_;
  std::map<std::string, ir::Signature::Key, std::less<>> root_keys_;

  // 展開中のツリー。calls_ は Tree の id ごとの呼び出し回数で、非公開キーの接頭辞に使う
  std::map<std::string, int> calls_;
  std::map<std::string, ir::Signature::Key, std::less<>> expanded_keys_;
  std::vector<ir::Variable> expanded_variables_;

  // リテラルが読めるかを試すための置き場
  Blackboard scratch_;
};

void FileAnalyzer::visit(const Element& tree, std::vector<std::string>& stack) {
  const std::string& id = *tree.attribute("id");
  if (trees_.count(id)) return;

  stack.push_back(id);

  std::vector<const Element*> calls;
  collect_calls(tree, calls);

  for (auto* call : calls) {
    const std::string* callee_id = call->attribute("id");
    if (!callee_id) continue;

    const Element& callee = this->tree(*callee_id, *call);
    if (std::find(stack.begin(), stack.end(), *callee_id) != stack.end()) fail(*call, "recursive SubTree '" + *callee_id + "'");

    visit(callee, stack);
  }

  stack.pop_back();
  trees_.emplace(id, analyze_tree(tree));
}

TreeParts FileAnalyzer::parts(const Element& tree) const {
  const std::string& id = *tree.attribute("id");
  TreeParts out;

  for (auto& child : tree.children) {
    if (child.name == "Variable") {
      if (out.body) fail(child, "<Variable> must come before the node of <Tree id=\"" + id + "\">");
      out.variables.push_back(&child);
      continue;
    }

    if (out.body) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child node");
    out.body = &child;
  }

  if (!out.body) fail(tree, "<Tree id=\"" + id + "\"> must have exactly one child node");
  return out;
}

FileAnalyzer::TreeInfo FileAnalyzer::analyze_tree(const Element& tree) {
  reset();
  expanding_ = false;

  TreeParts tree_parts = parts(tree);
  for (auto* element : tree_parts.variables) add_variable(*element);

  // codes_ が指すスクリプトを生かしておくため、シグネチャを作るまで持つ
  auto body = node(*tree_parts.body, Scope{}, "");

  TreeInfo info;
  info.signature = signature(strict_);
  info.variables = std::move(variables_);
  return info;
}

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
  if (variable.name[0] == '@') fail(element, at_message);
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

void FileAnalyzer::check_call(const Element& element, const std::string& id, const ir::Signature& callee) {
  bool autoremap = false;
  std::set<std::string, std::less<>> given;

  for (auto& [attribute_name, attribute_value] : element.attributes) {
    if (attribute_name == "id" || attribute_name == "name") continue;

    if (attribute_name == "_autoremap") {
      if (attribute_value != "true" && attribute_value != "false") fail(element, "_autoremap must be true or false");
      autoremap = attribute_value == "true";
      continue;
    }

    auto found = callee.keys.find(attribute_name);
    if (found == callee.keys.end()) fail(element, "tree '" + id + "' has no key '" + attribute_name + "'");

    given.insert(attribute_name);
    const ir::Signature::Key& key = found->second;

    if (is_key(attribute_value)) {
      std::string target = strip_braces(attribute_value);

      if (!target.empty() && target[0] == '@') {
        add_root_key(target.substr(1), key, element.location);
        continue;
      }

      if (key.exact || !key.type) key_uses_.push_back({target, key.type, element.location});
      else script_uses_.push_back({target, script_type_of(*key.type), element.location});

      if (key.written) written_.insert(target);
      continue;
    }

    const std::string description = "key '" + attribute_name + "' of tree '" + id + "'";
    if (key.written) fail(element, "cannot pass the literal '" + attribute_value + "' to " + description + ", which the tree writes");
    if (!key.type) continue;

    if (!key.type->parse) fail(element, description + " is " + describe(key) + ", which cannot be written as a literal");

    SlotBase* slot = scratch_.anonymous(*key.type);
    if (!key.type->parse(*slot, attribute_value)) {
      fail(element, description + ": cannot read '" + attribute_value + "' as " + describe(key));
    }
  }

  for (auto& [key, entry] : callee.root_keys) add_root_key(key, entry, entry.location);

  if (!autoremap) return;

  for (auto& [key, entry] : callee.keys) {
    if (given.count(key) || key[0] == '_') continue;

    if (entry.exact || !entry.type) key_uses_.push_back({key, entry.type, element.location});
    else script_uses_.push_back({key, script_type_of(*entry.type), element.location});

    if (entry.written) written_.insert(key);
  }
}

void FileAnalyzer::add_root_key(const std::string& key, const ir::Signature::Key& entry, Location location) {
  ir::Signature::Key added = entry;
  added.location = location;

  auto [found, inserted] = root_keys_.emplace(key, added);
  if (inserted) return;

  if (!compatible(found->second, added)) {
    fail(location, "'@" + key + "' is " + describe(added) + " here, but " + describe(found->second) + " in " + where(found->second.location));
  }

  found->second.written |= added.written;
  if (!found->second.type || (added.exact && !found->second.exact)) {
    found->second.type = added.type;
    found->second.exact = added.exact;
  }
}

void FileAnalyzer::map_keys(const Scope& scope, const TreeInfo& callee) {
  auto add = [&](const std::string& key, const ir::Signature::Key& entry) {
    auto [found, inserted] = expanded_keys_.emplace(key, entry);
    if (!inserted && (!found->second.type || (entry.exact && !found->second.exact))) found->second = entry;
  };

  for (auto& [key, entry] : callee.signature.keys) {
    std::string resolved = scope.value("{" + key + "}");
    if (is_key(resolved)) add(strip_braces(resolved), entry);
  }

  for (auto& [key, entry] : callee.signature.root_keys) add(key, entry);

  // 呼び出し側につながった変数の初期値は、呼び出し側が決める
  for (auto& variable : callee.variables) {
    std::string resolved = scope.value("{" + variable.name + "}");
    if (resolved != "{" + scope.prefix + variable.name + "}") continue;

    ir::Variable renamed = variable;
    renamed.name = strip_braces(resolved);
    expanded_variables_.push_back(std::move(renamed));
  }
}

ir::Tree FileAnalyzer::expand_tree(const Element& tree, const ir::KeyTypeTable* existing_keys) {
  reset();
  expanding_ = true;

  const TreeInfo& info = trees_.find(*tree.attribute("id"))->second;

  Scope scope;
  scope.signature = &info.signature;
  map_keys(scope, info);

  ir::Tree out;
  out.root = node(*parts(tree).body, scope, "");
  out.signature = info.signature;
  out.variables = std::move(expanded_variables_);

  if (existing_keys) {
    for (auto& [key, entry] : info.signature.root_keys) {
      auto own = info.signature.keys.find(key);
      if (own == info.signature.keys.end() || compatible(own->second, entry)) continue;

      fail(entry.location, "'@" + key + "' is " + describe(entry) + " here, but " + describe(own->second) + " in " + where(own->second.location));
    }

    for (auto& [key, entry] : expanded_keys_) {
      auto existing = existing_keys->find(key);
      if (existing == existing_keys->end() || !entry.type) continue;

      ir::Signature::Key slot{existing->second, true, false, {}};
      if (!compatible(entry, slot)) {
        fail(entry.location, "'" + key + "' is " + describe(entry) + " here, but " + type_name(*existing->second) + " in the blackboard");
      }

      // スクリプトの型だけが決まったキーは、既存のスロットの型をそのまま使う
      entry.type = existing->second;
      entry.exact = true;
    }
  }

  for (auto& [key, entry] : expanded_keys_) {
    if (!entry.type) continue;

    out.keys[key] = entry.type;

    script::Type type = script_type_of(*entry.type);
    if (type != script::Type::Unknown) out.environment[key] = {type, true};
  }

  return out;
}

void FileAnalyzer::remap(script::Expression& expression, const Scope& scope) const {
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

std::shared_ptr<script::Code> FileAnalyzer::code(const Element& element, const char* key, bool condition, const Scope& scope) {
  const std::string* source = element.attribute(key);
  if (!source) fail(element, "<" + element.name + "> requires '" + key + "'");

  auto code = condition ? script::parse_condition(*source, file_, locations(element, key))
                        : script::parse_script(*source, file_, locations(element, key));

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
    written_.insert(statement.variable);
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
    if (is_key(attribute_value) && attribute_value[1] == '@') fail(element, at_message);

    ir::Argument argument = argument_of(scope.value(attribute_value));

    if (!schema) {
      if (argument.form == ir::Argument::Form::Key) key_uses_.push_back({argument.text, nullptr, element.location});
    } else {
      const NodeSchema::Port* port = schema->port(attribute_name);
      if (!port) fail(element, "<" + element.name + "> has no port '" + attribute_name + "'");

      const std::string description = "port '" + attribute_name + "' of <" + element.name + ">";

      if (argument.form == ir::Argument::Form::Key) {
        key_uses_.push_back({argument.text, port->type, element.location});
        if (port->output) written_.insert(argument.text);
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

std::unique_ptr<ir::Node> FileAnalyzer::node(const Element& element, const Scope& scope, const std::string& path) {
  const std::string* given_name = element.attribute("name");
  std::string name = path + (given_name ? *given_name : element.name);

  if (element.name == "SubTree") {
    const std::string* id = element.attribute("id");
    if (!id) fail(element, "<SubTree> requires 'id'");
    if (!element.children.empty()) fail(element, "<SubTree> must not have children");

    const Element& callee = tree(*id, element);
    const TreeInfo& info = trees_.find(*id)->second;

    if (!expanding_) {
      check_call(element, *id, info.signature);

      // 単体の解析では呼び出し先の中身を見ないので、場所だけ埋める
      auto out = std::make_unique<ir::Action>();
      out->name = name;
      out->location = element.location;
      out->type = element.name;
      return out;
    }

    const std::string& call_name = given_name ? *given_name : *id;

    Scope inner;
    inner.parent = &scope;
    inner.prefix = scope.prefix + call_name + "#" + std::to_string(++calls_[*id]) + "/";
    inner.signature = &info.signature;

    for (auto& [attribute_name, attribute_value] : element.attributes) {
      if (attribute_name == "id" || attribute_name == "name") continue;

      if (attribute_name == "_autoremap") {
        inner.autoremap = attribute_value == "true";
        continue;
      }

      inner.arguments.emplace_back(attribute_name, scope.value(attribute_value));
    }

    map_keys(inner, info);
    return node(*parts(callee).body, inner, path + call_name + "/");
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

ir::Signature FileAnalyzer::signature(bool final) const {
  // C++ の型まで決まったキーと、それを決めた場所
  struct Known {
    const SlotType* type;
    Location location;
  };
  std::map<std::string, Known, std::less<>> known;
  std::map<std::string, Location, std::less<>> first_seen;

  for (auto& use : key_uses_) {
    first_seen.emplace(use.key, use.location);
    if (!use.type) continue;

    auto found = known.find(use.key);
    if (found == known.end()) {
      known[use.key] = {use.type, use.location};
      continue;
    }

    if (*found->second.type->type != *use.type->type) {
      fail(
          use.location,
          "'" + use.key + "' is " + type_name(*use.type) + " here, but " + type_name(*found->second.type) + " in " +
              where(found->second.location));
    }
  }

  script::Environment environment;

  // 外からスクリプトの型が決まるキー（<Variable> と、呼び出し先のスクリプトだけが使うキー）
  auto declare = [&](const std::string& name, script::Type type, Location location, const std::string& head) {
    first_seen.emplace(name, location);

    auto found = known.find(name);
    if (found != known.end() && script_type_of(*found->second.type) != type) {
      fail(location, head + ", but it is " + type_name(*found->second.type) + " in " + where(found->second.location));
    }

    auto previous = environment.find(name);
    if (previous != environment.end() && previous->second.type != type) {
      fail(location, head + ", but it is " + script::type_name(previous->second.type) + " in " + where(first_seen.at(name)));
    }

    environment[name] = {type, true};
  };

  for (auto& variable : variables_) {
    declare(variable.name, variable.type, variable.location, "<Variable " + variable.name + "> is declared " + script::type_name(variable.type));
  }

  for (auto& use : script_uses_) {
    declare(use.key, use.type, use.location, "'" + use.key + "' is " + script::type_name(use.type) + " here");
  }

  for (auto* code : codes_) {
    std::function<void(const script::Expression&)> walk;
    auto check = [&](const std::string& name, Location location) {
      first_seen.emplace(name, location);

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

  ir::Signature out;
  auto add = [&](const std::string& key, const SlotType* type, bool exact) {
    out.keys.emplace(key, ir::Signature::Key{type, exact, written_.count(key) > 0, first_seen.count(key) ? first_seen.at(key) : Location{}});
  };

  for (auto& [key, entry] : known) add(key, entry.type, true);
  for (auto& [name, variable] : environment) {
    add(name, variable.type != script::Type::Unknown ? &canonical_type(variable.type) : nullptr, false);
  }
  for (auto& [key, location] : first_seen) add(key, nullptr, false);

  out.root_keys = root_keys_;
  return out;
}

}  // namespace

ir::Module Analyzer::analyze(const Element& root, const std::string& file, std::string_view entry) {
  FileAnalyzer analyzer(root, file, catalog_, options_.strict);
  if (root.name != "Kodama") analyzer.fail(root, "root element must be <Kodama>");

  for (auto& [attribute_name, attribute_value] : root.attributes) {
    analyzer.fail(root, "<Kodama> has no attribute '" + attribute_name + "'");
  }

  for (auto& child : root.children) {
    if (child.name == "Variable") analyzer.fail(child, "<Variable> must be inside <Tree>");
    if (child.name != "Tree") analyzer.fail(child, "expected <Tree>, got <" + child.name + ">");

    const std::string* id = child.attribute("id");
    if (!id || id->empty()) analyzer.fail(child, "<Tree> requires 'id'");

    for (auto& [attribute_name, attribute_value] : child.attributes) {
      if (attribute_name != "id") analyzer.fail(child, "<Tree> has no attribute '" + attribute_name + "'");
    }

    for (auto& other : root.children) {
      if (&other == &child) break;
      if (*other.attribute("id") == *id) analyzer.fail(child, "duplicate tree '" + *id + "'");
    }
  }

  if (analyzer.tree_count() == 0) analyzer.fail(root, "no <Tree> defined");
  if (!entry.empty()) analyzer.tree(entry, root);

  analyzer.analyze_trees();

  ir::Module module;
  module.file = file;
  module.entry = std::string(entry);

  for (auto& tree : root.children) {
    const std::string& id = *tree.attribute("id");
    module.trees.emplace(id, analyzer.expand_tree(tree, id == entry ? &existing_keys_ : nullptr));
  }

  return module;
}

}  // namespace kodama

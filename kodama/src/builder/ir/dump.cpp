#include "builder/ir/dump.hpp"

#include <cstdio>
#include <vector>

#include "builder/ir/visitor.hpp"
#include "builder/type_name.hpp"
#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/boolean_literal.hpp"
#include "script/ast/call.hpp"
#include "script/ast/case_literal.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"
#include "script/ast/unary.hpp"
#include "script/ast/variable.hpp"

namespace kodama::builder::ir {

namespace {

const char* status_name(Status status) {
  switch (status) {
    case Status::Idle: return "Idle";
    case Status::Running: return "Running";
    case Status::Success: return "Success";
    case Status::Failure: return "Failure";
  }
  return "?";
}

std::string float_text(const double value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.17g", value);

  std::string out = text;
  // int と見分けられるように
  if (out.find_first_of(".eni") == std::string::npos) out += ".0";
  return out;
}

std::string call_text(const script::Call& call) {
  std::string out = call.condition + "(";
  for (size_t index = 0; index < call.arguments.size(); index++) {
    const script::CallArgument& argument = call.arguments[index];
    out += (index ? ", " : "") + argument.port + ": " + (argument.is_key ? argument.text : "'" + argument.text + "'");
  }
  return out + ")";
}

// 部分式は括弧で囲み、演算子の優先順位を読み手に考えさせない
std::string expression_text(const script::Expression& expression, bool top) {
  if (auto* literal = as<script::BooleanLiteral>(expression)) return literal->value ? "true" : "false";
  if (auto* literal = as<script::IntegerLiteral>(expression)) return std::to_string(literal->value);
  if (auto* literal = as<script::FloatLiteral>(expression)) return float_text(literal->value);
  if (auto* literal = as<script::StringLiteral>(expression)) return "'" + literal->value + "'";

  // 比べる変数の型に合わせて読むので、書かれたままを出す
  if (auto* literal = as<script::CaseLiteral>(expression)) return literal->text;

  if (auto* variable = as<script::Variable>(expression)) return variable->key;
  if (auto* call = as<script::Call>(expression)) return call_text(*call);
  if (auto* unary = as<script::Unary>(expression)) return symbol_of(unary->unary_operator) + expression_text(*unary->operand, false);

  std::string out;
  if (auto* conditional = as<script::Conditional>(expression)) {
    out = expression_text(*conditional->condition, false) + " ? " + expression_text(*conditional->when_true, false) + " : " +
          expression_text(*conditional->when_false, false);
  } else {
    auto& binary = *as<script::Binary>(expression);
    out = expression_text(*binary.left, false) + " " + symbol_of(binary.binary_operator) + " " + expression_text(*binary.right, false);
  }
  return top ? out : "(" + out + ")";
}

std::string ports_text(const Ports& ports) {
  std::string out;
  for (auto& [port, argument] : ports) {
    out += " " + port + "=";
    out += argument.form == Argument::Form::Key ? "{" + argument.text + "}" : "\"" + argument.text + "\"";
  }
  return out;
}

class Dumper final : public Visitor {
 public:
  std::string out;

  void dump(const Node& node, const int depth, const std::string& label) {
    depth_ = depth;
    label_ = label;
    node.accept(*this);
  }

  void visit(const Action& node) override { line(node, "Action " + node.type + ports_text(node.ports)); }
  void visit(const Constant& node) override { line(node, std::string("Constant ") + status_name(node.status)); }

  void visit(const Script& node) override {
    std::string head = "Script {";
    for (size_t index = 0; index < node.statements.size(); index++) {
      auto& statement = node.statements[index];
      head += (index ? "; " : " ") + statement.variable + " " + symbol_of(statement.assignment_operator) + " " +
              expression_text(*statement.value, true);
    }
    line(node, head + " }");
  }

  void visit(const Decorator& node) override { decorator(node, kind_name(node.kind)); }
  void visit(const Repeat& node) override { decorator(node, "Repeat cycles=" + std::to_string(node.limit)); }
  void visit(const Retry& node) override { decorator(node, "Retry attempts=" + std::to_string(node.limit)); }
  void visit(const Timeout& node) override { decorator(node, "Timeout milliseconds=" + std::to_string(node.milliseconds)); }
  void visit(const Delay& node) override { decorator(node, "Delay milliseconds=" + std::to_string(node.milliseconds)); }

  void visit(const If& node) override {
    decorator(node, "If [" + expression_text(*node.condition, true) + "] else=" + status_name(node.otherwise));
  }

  void visit(const While& node) override {
    decorator(node, "While [" + expression_text(*node.condition, true) + "] loop_count=" + std::to_string(node.loop_count) +
                        " else=" + status_name(node.otherwise));
  }

  void visit(const CustomDecorator& node) override { decorator(node, "CustomDecorator " + node.type + ports_text(node.ports)); }

  void visit(const Control& node) override { control(node, kind_name(node.kind)); }

  void visit(const Parallel& node) override {
    control(node, "Parallel success_threshold=" + std::to_string(node.success_threshold) +
                      " failure_threshold=" + std::to_string(node.failure_threshold));
  }

  // 全部の子の終了を待つので、成功のしきい値は子の数
  void visit(const ParallelAll& node) override {
    control(node, "ParallelAll success_threshold=" + std::to_string(node.children.size()) +
                      " failure_threshold=" + std::to_string(node.failure_threshold));
  }

  void visit(const IfElse& node) override { control(node, "IfElse", {"then [" + expression_text(*node.condition, true) + "]", "else"}); }

  void visit(const Switch& node) override {
    std::vector<std::string> labels;
    for (auto& condition : node.cases) labels.push_back("case [" + expression_text(*condition, true) + "]");
    labels.push_back("default");
    control(node, "Switch", labels);
  }

  void visit(const CustomControl& node) override { control(node, "CustomControl " + node.type + ports_text(node.ports)); }

 private:
  void line(const Node& node, const std::string& head) {
    out += std::string(depth_ * 2, ' ');
    if (!label_.empty()) out += label_ + ": ";
    out += head + "  \"" + node.name + "\"  (" + to_string(node.location) + ")\n";
  }

  void decorator(const SingleChildNode& node, const std::string& head) {
    line(node, head);
    dump(*node.child, depth_ + 1, "");
  }

  // labels は子ごとの見出し。空なら付けない
  void control(const MultipleChildrenNode& node, const std::string& head, const std::vector<std::string>& labels = {}) {
    line(node, head);
    const int child_depth = depth_ + 1;
    for (size_t index = 0; index < node.children.size(); index++) {
      dump(*node.children[index], child_depth, labels.empty() ? "" : labels[index]);
    }
  }

  // これから出すノードの深さと見出し
  int depth_ = 0;
  std::string label_;
};

}  // namespace

std::string dump(const Tree& tree) {
  Dumper dumper;

  dumper.out += "variables:\n";
  for (auto& variable : tree.variables) {
    dumper.out += "  " + variable.name + ": " + script::type_name(variable.type);
    if (variable.initial_value) dumper.out += " = \"" + *variable.initial_value + "\"";
    dumper.out += "  (" + to_string(variable.location) + ")\n";
  }

  dumper.out += "keys:\n";
  for (auto& [key, type] : tree.keys) {
    dumper.out += "  " + key + ": " + (type ? type_name(*type) : "?");

    auto found = tree.environment.find(key);
    if (found != tree.environment.end()) dumper.out += std::string("  script=") + script::type_name(found->second.type);
    dumper.out += "\n";
  }

  dumper.out += "slot_layout:\n";
  for (size_t index = 0; index < tree.slot_layout.size(); index++) {
    auto& [key, type] = tree.slot_layout[index];
    dumper.out += "  " + std::to_string(index) + " " + key + ": " + type_name(*type) + "\n";
  }

  dumper.out += "root:\n";
  if (tree.root) dumper.dump(*tree.root, 1, "");
  return dumper.out;
}

}  // namespace kodama::builder::ir

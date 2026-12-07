#include "builder/ir_dump.hpp"

#include <cstdio>

#include "builder/type_name.hpp"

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

const char* operation_symbol(script::Operation operation) {
  using script::Operation;
  switch (operation) {
    case Operation::Negate: return "-";
    case Operation::Not: return "!";
    case Operation::Multiply: return "*";
    case Operation::Divide: return "/";
    case Operation::Modulo: return "%";
    case Operation::Add: return "+";
    case Operation::Subtract: return "-";
    case Operation::Less: return "<";
    case Operation::LessEqual: return "<=";
    case Operation::Greater: return ">";
    case Operation::GreaterEqual: return ">=";
    case Operation::Equal: return "==";
    case Operation::NotEqual: return "!=";
    case Operation::And: return "&&";
    case Operation::Or: return "||";
    default: return "?";
  }
}

const char* assign_symbol(script::Assign assign) {
  switch (assign) {
    case script::Assign::Set: return ":=";
    case script::Assign::Add: return "+=";
    case script::Assign::Subtract: return "-=";
    case script::Assign::Multiply: return "*=";
    case script::Assign::Divide: return "/=";
  }
  return "?";
}

// 部分式は括弧で囲み、演算子の優先順位を読み手に考えさせない
std::string expression_text(const script::Expression& expression, bool top) {
  using script::Operation;
  const auto& children = expression.children;

  switch (expression.operation) {
    case Operation::Literal:
      // Switch の case は比べる変数の型に合わせて読むので、書かれたままを出す
      if (expression.flexible) return expression.text;

      switch (expression.literal_type) {
        case script::Type::Boolean: return expression.boolean ? "true" : "false";
        case script::Type::Integer: return std::to_string(expression.integer);
        case script::Type::Float: {
          char text[32];
          std::snprintf(text, sizeof text, "%.17g", expression.number);
          std::string out = text;
          // int と見分けられるように
          if (out.find_first_of(".eni") == std::string::npos) out += ".0";
          return out;
        }
        default: return "'" + expression.text + "'";
      }

    case Operation::Variable: return expression.text;

    case Operation::Call: {
      std::string out = expression.text + "(";
      for (size_t index = 0; index < expression.arguments.size(); index++) {
        const script::CallArgument& argument = expression.arguments[index];
        out += (index ? ", " : "") + argument.port + ": " + (argument.is_key ? argument.text : "'" + argument.text + "'");
      }
      return out + ")";
    }

    case Operation::Negate:
    case Operation::Not: return operation_symbol(expression.operation) + expression_text(children[0], false);

    case Operation::Conditional: {
      std::string out = expression_text(children[0], false) + " ? " + expression_text(children[1], false) + " : " +
                        expression_text(children[2], false);
      return top ? out : "(" + out + ")";
    }

    default: {
      std::string out = expression_text(children[0], false) + " " + operation_symbol(expression.operation) + " " +
                        expression_text(children[1], false);
      return top ? out : "(" + out + ")";
    }
  }
}

std::string ports_text(const Ports& ports) {
  std::string out;
  for (auto& [port, argument] : ports) {
    out += " " + port + "=";
    out += argument.form == Argument::Form::Key ? "{" + argument.text + "}" : "\"" + argument.text + "\"";
  }
  return out;
}

class Dumper {
 public:
  std::string out;

  void node(const Node& node, int depth, const std::string& label) {
    std::string line(depth * 2, ' ');
    if (!label.empty()) line += label + ": ";
    line += head(node);
    line += "  \"" + node.name + "\"  (" + to_string(node.location) + ")";
    out += line + "\n";

    if (auto* decorator = as<Decorator>(node)) {
      this->node(*decorator->child, depth + 1, "");
      return;
    }

    auto* control = as<Control>(node);
    if (!control) return;

    for (size_t index = 0; index < control->children.size(); index++) {
      this->node(*control->children[index], depth + 1, child_label(*control, index));
    }
  }

 private:
  static std::string head(const Node& node) {
    if (auto* action = as<Action>(node)) return "Action " + action->type + ports_text(action->ports);
    if (auto* constant = as<Constant>(node)) return std::string("Constant ") + status_name(constant->status);

    if (auto* script = as<Script>(node)) {
      std::string out = "Script {";
      for (size_t index = 0; index < script->statements.size(); index++) {
        auto& statement = script->statements[index];
        out += (index ? "; " : " ") + statement.variable + " " + assign_symbol(statement.operation) + " " +
               expression_text(statement.value, true);
      }
      return out + " }";
    }

    if (auto* decorator = as<Decorator>(node)) {
      std::string out = kind_name(decorator->kind);
      switch (decorator->kind) {
        case Kind::Repeat: return out + " cycles=" + std::to_string(decorator->parameter);
        case Kind::Retry: return out + " attempts=" + std::to_string(decorator->parameter);
        case Kind::Timeout:
        case Kind::Delay: return out + " milliseconds=" + std::to_string(decorator->parameter);
        case Kind::If:
          return out + " [" + expression_text(*decorator->condition, true) + "] else=" +
                 status_name(static_cast<Status>(decorator->second_parameter));
        case Kind::While:
          return out + " [" + expression_text(*decorator->condition, true) + "] loop_count=" + std::to_string(decorator->parameter) +
                 " else=" + status_name(static_cast<Status>(decorator->second_parameter));
        case Kind::CustomDecorator: return out + " " + decorator->type + ports_text(decorator->ports);
        default: return out;
      }
    }

    auto& control = *as<Control>(node);
    std::string out = kind_name(control.kind);
    switch (control.kind) {
      case Kind::Parallel:
      case Kind::ParallelAll:
        return out + " success_threshold=" + std::to_string(control.parameter) + " failure_threshold=" + std::to_string(control.second_parameter);
      case Kind::CustomControl: return out + " " + control.type + ports_text(control.ports);
      default: return out;
    }
  }

  static std::string child_label(const Control& control, size_t index) {
    if (control.kind == Kind::IfElse) {
      return index == 0 ? "then [" + expression_text(*control.cases[0], true) + "]" : "else";
    }
    if (control.kind == Kind::Switch) {
      return index < control.cases.size() ? "case [" + expression_text(*control.cases[index], true) + "]" : "default";
    }
    return "";
  }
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
  if (tree.root) dumper.node(*tree.root, 1, "");
  return dumper.out;
}

}  // namespace kodama::builder::ir

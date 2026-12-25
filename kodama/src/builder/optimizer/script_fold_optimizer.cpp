#include "builder/optimizer/script_fold_optimizer.hpp"

#include <utility>

#include "builder/ir/if.hpp"
#include "builder/ir/if_else.hpp"
#include "builder/ir/script.hpp"
#include "builder/ir/switch.hpp"
#include "builder/ir/while.hpp"
#include "core/as.hpp"
#include "script/ast/binary.hpp"
#include "script/ast/boolean_literal.hpp"
#include "script/ast/case_literal.hpp"
#include "script/ast/conditional.hpp"
#include "script/ast/float_literal.hpp"
#include "script/ast/integer_literal.hpp"
#include "script/ast/string_literal.hpp"
#include "script/ast/unary.hpp"
#include "script/compile/compiler.hpp"

namespace kodama::builder {

using script::BinaryOperator;
using script::ExpressionPointer;

namespace {

bool is_literal(const ExpressionPointer& expression) {
  return as<script::IntegerLiteral>(*expression) || as<script::FloatLiteral>(*expression) || as<script::BooleanLiteral>(*expression) ||
         as<script::StringLiteral>(*expression) || as<script::CaseLiteral>(*expression);
}

// 畳んだ式を返す。変わらなければ expression をそのまま返す
ExpressionPointer fold(const ExpressionPointer& expression);

ExpressionPointer fold_unary(const ExpressionPointer& expression, const script::Unary& unary) {
  ExpressionPointer operand = fold(unary.operand);

  // !!x → x
  if (auto* inner = as<script::Unary>(*operand)) {
    if (unary.unary_operator == script::UnaryOperator::Not && inner->unary_operator == script::UnaryOperator::Not) return inner->operand;
  }

  if (is_literal(operand)) return script::evaluate_literals(script::Unary(unary.location, unary.unary_operator, operand));
  if (operand == unary.operand) return expression;
  return std::make_shared<script::Unary>(unary.location, unary.unary_operator, std::move(operand));
}

ExpressionPointer fold_binary(const ExpressionPointer& expression, const script::Binary& binary) {
  ExpressionPointer left = fold(binary.left);
  ExpressionPointer right = fold(binary.right);

  if (is_literal(left) && is_literal(right)) {
    return script::evaluate_literals(script::Binary(binary.location, binary.binary_operator, left, right));
  }

  // && の true と || の false は結果に影響しない。逆の値なら、それが結果になる
  if (binary.binary_operator == BinaryOperator::And || binary.binary_operator == BinaryOperator::Or) {
    const bool ignored = binary.binary_operator == BinaryOperator::And;
    if (auto* literal = as<script::BooleanLiteral>(*left)) return literal->value == ignored ? right : left;
    if (auto* literal = as<script::BooleanLiteral>(*right)) return literal->value == ignored ? left : right;
  }

  if (left == binary.left && right == binary.right) return expression;
  return std::make_shared<script::Binary>(binary.location, binary.binary_operator, std::move(left), std::move(right));
}

ExpressionPointer fold_conditional(const ExpressionPointer& expression, const script::Conditional& conditional) {
  ExpressionPointer condition = fold(conditional.condition);
  ExpressionPointer when_true = fold(conditional.when_true);
  ExpressionPointer when_false = fold(conditional.when_false);

  // int と float の枝なら結果は float になる。型を変えないよう、条件だけがリテラルのときは残す
  if (is_literal(condition) && is_literal(when_true) && is_literal(when_false)) {
    return script::evaluate_literals(script::Conditional(conditional.location, condition, when_true, when_false));
  }

  if (condition == conditional.condition && when_true == conditional.when_true && when_false == conditional.when_false) return expression;
  return std::make_shared<script::Conditional>(conditional.location, std::move(condition), std::move(when_true), std::move(when_false));
}

ExpressionPointer fold(const ExpressionPointer& expression) {
  if (auto* unary = as<script::Unary>(*expression)) return fold_unary(expression, *unary);
  if (auto* binary = as<script::Binary>(*expression)) return fold_binary(expression, *binary);
  if (auto* conditional = as<script::Conditional>(*expression)) return fold_conditional(expression, *conditional);
  return expression;
}

// 書き換えたら true
bool fold_in_place(ExpressionPointer& expression) {
  ExpressionPointer folded = fold(expression);
  if (folded == expression) return false;

  expression = std::move(folded);
  return true;
}

}  // namespace

bool ScriptFoldOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* if_node = as<ir::If>(*node)) return fold_in_place(if_node->condition);
  if (auto* while_node = as<ir::While>(*node)) return fold_in_place(while_node->condition);
  if (auto* if_else = as<ir::IfElse>(*node)) return fold_in_place(if_else->condition);

  bool changed = false;
  if (auto* switch_node = as<ir::Switch>(*node)) {
    for (auto& condition : switch_node->cases) changed |= fold_in_place(condition);
  }
  if (auto* script = as<ir::Script>(*node)) {
    for (auto& statement : script->statements) changed |= fold_in_place(statement.value);
  }
  return changed;
}

}  // namespace kodama::builder

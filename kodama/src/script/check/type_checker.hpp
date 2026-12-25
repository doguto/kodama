#pragma once
#include <vector>

#include "script/ast/expression.hpp"
#include "script/ast/statement.hpp"
#include "script/check/environment.hpp"
#include "script/check/type.hpp"

namespace kodama::script {

// 代入から変数の型を不動点まで推論し、すべての式と代入を型検査する。
//   final = false（登録内容を知らない検査ツール）: 型の決まらない変数は未登録の葉のポート由来かもしれないので保留
//   final = true : 型の決まらない変数はエラー
// 推論では int に float を代入すると float に広げる。それ以外の食い違いはエラー。
void infer(
  const std::vector<ExpressionPointer>& conditions,
  const std::vector<Statement>& statements,
  Environment& environment,
  bool final
);

// 検査済みの前提
Type type_of(const Expression& expression, const Environment& environment);

}  // namespace kodama::script

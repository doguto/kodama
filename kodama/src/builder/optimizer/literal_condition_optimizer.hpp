#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// 条件がリテラルの If / While / IfElse を外す。条件の式は ScriptFoldOptimizer が先に畳む。
// SubTree にリテラルを渡すと呼び出し先の変数はリテラルになるので、ここで子を実行するかが決まる
//   If(true, x) / While(true, x, loop_count=1) → x
//   While(true, x, loop_count=n) → Repeat(x, n)（子が Success の間 n 回入り直すだけなので同じ）
//   If(false, x) / While(false, x) → else の Status の定数
//   IfElse(true, x, y) → x、IfElse(false, x, y) → y
class LiteralConditionOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

#pragma once
#include <memory>

#include "builder/ir.hpp"

namespace kodama::builder {

// 条件がリテラルの分岐を外す。条件の式は ScriptFoldOptimizer が先に畳む。
// SubTree にリテラルを渡すと呼び出し先の変数はリテラルになるので、ここで分岐が決まる
//   If(true, x) / While(true, x, loop_count=1) → x
//   While(true, x, loop_count=n) → Repeat(x, n)（子が Success の間 n 回入り直すだけなので同じ）
//   If(false, x) / While(false, x) → else の Status の定数
//   IfElse(true, x, y) → x、IfElse(false, x, y) → y
//   Switch: case は前から順に評価され、最初に真の case の子を選ぶので、偽の case は子ごと消し、
//           真の case はその子を default にして後ろを消す。case がなくなれば default の子
class BranchOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

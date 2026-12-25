#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// Switch のリテラルの case を外す。条件の式は ScriptFoldOptimizer が先に畳む。
// case は前から順に評価され、最初に真の case の子を選ぶので、
//   偽の case → 子ごと消す
//   真の case → その子を default にして後ろを消す
//   case がなくなった → default の子
class LiteralCaseOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

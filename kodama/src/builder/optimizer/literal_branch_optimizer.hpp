#pragma once
#include <memory>

#include "builder/ir.hpp"

namespace kodama::builder {

// 条件がリテラルの IfElse を、選ばれる側の子にする。条件の式は ScriptFoldOptimizer が先に畳む
//   IfElse(true, x, y) → x、IfElse(false, x, y) → y
class LiteralBranchOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

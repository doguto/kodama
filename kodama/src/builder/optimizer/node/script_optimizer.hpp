#pragma once
#include <memory>

#include "builder/ir.hpp"

namespace kodama::builder {

// <Script> / <Condition>。リテラルだけの部分式を、実行時に評価したときと同じ値に畳む（script_fold_optimizer.hpp）。
// SubTree の引数にリテラルを渡すと呼び出し先の変数はリテラルになるので、ここで条件が定数になる。
// 条件がリテラルになった <Condition> は定数にする
class ScriptOptimizer {
 public:
  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Script> node) const;
};

}  // namespace kodama::builder

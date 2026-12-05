#pragma once
#include <memory>

#include "compiler/ir.hpp"

namespace kodama::optimizer {

// <Script> / <Condition>。リテラルだけの部分式を、Program が評価したときと同じ値に畳む（script/fold.hpp）。
// SubTree の引数にリテラルを渡すと呼び出し先の変数はリテラルになるので、ここで条件が定数になる
class ScriptOptimizer {
 public:
  std::unique_ptr<ir::Node> rebuild(std::unique_ptr<ir::Script> node) const;
};

}  // namespace kodama::optimizer

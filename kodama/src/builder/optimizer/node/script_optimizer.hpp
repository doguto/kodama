#pragma once
#include <memory>

#include "builder/ir.hpp"

namespace kodama::builder {

// <Script>。リテラルだけの部分式を、実行時に評価したときと同じ値に畳む（script_fold_optimizer.hpp）
class ScriptOptimizer {
 public:
  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Script> node) const;
};

}  // namespace kodama::builder

#pragma once
#include <memory>

#include "builder/catalog.hpp"
#include "builder/ir.hpp"

namespace kodama::builder {

// If・While。条件の式を畳み、条件がリテラルになれば分岐を外す
//   If(true, x) / While(true, x, 1) → x、While(true, x, n) → Repeat(x, n)、If(false, x) / While(false, x) → else の Status の定数
class IfOptimizer {
 public:
  explicit IfOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Decorator> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::builder

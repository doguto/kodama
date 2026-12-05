#pragma once
#include <memory>

#include "builder/catalog.hpp"
#include "builder/ir.hpp"

namespace kodama::builder {

// IfElse。条件の式を畳み、条件がリテラルになれば分岐を外す
//   IfElse(true, x, y) → x、IfElse(false, x, y) → y
class IfElseOptimizer {
 public:
  explicit IfElseOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Control> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::builder

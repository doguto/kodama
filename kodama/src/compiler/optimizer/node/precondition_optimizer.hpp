#pragma once
#include <memory>

#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"

namespace kodama::optimizer {

// Precondition。条件の式を畳み、条件がリテラルになれば分岐を外す
//   Precondition(true, x) → x、Precondition(false, x) → else の Status の定数
class PreconditionOptimizer {
 public:
  explicit PreconditionOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> rebuild(std::unique_ptr<ir::Decorator> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::optimizer

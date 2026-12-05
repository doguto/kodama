#pragma once
#include <memory>

#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"

namespace kodama::optimizer {

// 登録されたノード。組み込みの AlwaysSuccess / AlwaysFailure は、同じ Status を返す定数の <Condition> にする
// （副作用がなく、いつも同じ Status を返す純粋な葉なので）。ユーザーが同じ名前で登録し直したものはそのまま
class ActionOptimizer {
 public:
  explicit ActionOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> rebuild(std::unique_ptr<ir::Action> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::optimizer

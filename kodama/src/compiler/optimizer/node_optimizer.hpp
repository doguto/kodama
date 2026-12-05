#pragma once
#include <memory>

#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"

namespace kodama::optimizer {

// ノードを種類ごとの Optimizer に振り分け、実行結果を変えずに組み立て直した部分木を返す。
// 各 Optimizer は先に子をここで組み立て直してから自分を組み立て直すので、親から見た子はいつも組み立て直し済み
class NodeOptimizer {
 public:
  explicit NodeOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> rebuild(std::unique_ptr<ir::Node> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::optimizer

#pragma once
#include "builder/catalog.hpp"
#include "builder/ir.hpp"
#include "kodama/blackboard/blackboard.hpp"

namespace kodama::builder {

// Analyzer が作った ir::Module を、実行結果を変えずに速く動く形にする。誤りは報告しない。
// 最適化するのは入口のツリーだけ（Generator が使うのは入口のツリーだけなので）
class Optimizer {
 public:
  // catalog は組み込みの定数の葉を見分けるため、blackboard はすでにあるスロットを配置から外すために使う
  Optimizer(const NodeCatalog& catalog, const Blackboard& blackboard) : catalog_(catalog), blackboard_(blackboard) {}

  void optimize(ir::Module& module) const;

 private:
  const NodeCatalog& catalog_;
  const Blackboard& blackboard_;
};

}  // namespace kodama::builder

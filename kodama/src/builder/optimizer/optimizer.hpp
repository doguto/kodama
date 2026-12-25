#pragma once
#include <memory>

#include "builder/component_registry.hpp"
#include "builder/ir/tree.hpp"
#include "kodama/blackboard/blackboard.hpp"

namespace kodama::builder {

// Analyzer が作った入口のツリーを、実行結果を変えずに速く動く形にする。誤りは報告しない。
// 最適化は種類ごとの Optimizer に分かれていて、それぞれノード1つをその場で書き換える。
// ここではツリーを子から親へたどり、ノードごとに、どの Optimizer も書き換えなくなるまで順に当てる。
// 子を先に済ませるので、子が定数や Script になったことを親の Optimizer が使える
class Optimizer {
 public:
  // registry は組み込みの定数の葉を見分けるため、blackboard はすでにあるスロットを配置から外すために使う
  Optimizer(const ComponentRegistry& registry, const Blackboard& blackboard) : registry_(registry), blackboard_(blackboard) {}

  void optimize(ir::Tree& tree) const;

 private:
  void optimize(std::unique_ptr<ir::Node>& node) const;
  bool rewrite(std::unique_ptr<ir::Node>& node) const;

  const ComponentRegistry& registry_;
  const Blackboard& blackboard_;
};

}  // namespace kodama::builder

#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// 子が1つだけの Sequence / SequenceWithMemory / Fallback / Parallel / ParallelAll を、その子にする。
// Parallel のしきい値は 1 から子の数までなので、子が1つならどちらも 1 で、子の結果をそのまま返す
class SingleChildOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

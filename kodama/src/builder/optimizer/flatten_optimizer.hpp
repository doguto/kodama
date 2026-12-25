#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// Sequence / SequenceWithMemory / Fallback の子にある同じ種類の制御ノードを、その子たちで置き換える。
// 子を前から順に実行するので、入れ子を開いても実行順と結果は変わらない
class FlattenOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

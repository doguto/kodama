#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// 子の結果をそのまま返すデコレータを外す
//   Repeat(x, 1) / Retry(x, 1) → x（子を1回実行してその結果を返す）
//   Delay(x, <=0) → x（待たずに子を実行する）
class TransparentDecoratorOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

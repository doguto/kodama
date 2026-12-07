#pragma once
#include <memory>

#include "builder/ir.hpp"

namespace kodama::builder {

// 何もしないか、結果が決まっているデコレータを外す
//   Repeat(x, 1) / Retry(x, 1) / Delay(x, <=0) → x（子の結果をそのまま返す）
//   Timeout(x, <=0) → Failure（子を実行する前に時間切れになる）
class TrivialDecoratorOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

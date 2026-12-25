#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// Sequence / SequenceWithMemory / Fallback の定数の子を外す
//   次へ進む定数（Sequence 系の Success、Fallback の Failure）→ 消す
//   止める定数 → 後ろの子には届かないので、後ろを消す
//   子がなくなった → 次へ進む Status の定数
class ConstantChildOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

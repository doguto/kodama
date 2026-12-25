#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// 子の Success / Failure を付け替えるだけのデコレータ（Inverter / ForceSuccess / ForceFailure）を畳む
//   子が定数 → 付け替えた Status の定数
//   付け替えの入れ子 → 1つの付け替え（Inverter(Inverter(x)) のように恒等になれば x）
class StatusMapOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

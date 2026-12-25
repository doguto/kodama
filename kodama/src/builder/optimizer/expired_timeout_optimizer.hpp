#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// 時間が 0 以下の Timeout を Failure の定数にする。子を実行する前に時間切れになり、Failure を返すので
class ExpiredTimeoutOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder

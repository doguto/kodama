#pragma once
#include <memory>

#include "builder/catalog.hpp"
#include "builder/ir.hpp"

namespace kodama::builder {

// Precondition 以外のデコレータ。結果を変えないものは外し、Status の付け替えはまとめる
//   Repeat(1) / Retry(1) / Delay(<=0) → 子（子を1回だけ、待たずに実行して、その結果を返す）
//   Timeout(<=0) → Failure の定数（子を実行せずに Failure を返す）
//   Inverter / ForceSuccess / ForceFailure の連なり → 1つ（合成も Success / Failure の付け替え。恒等なら両方外す）
//   Inverter(Condition(c)) → Condition(!c)、ForceSuccess(Condition(c)) → Success の定数、Inverter(定数) → 定数
//     （<Condition> は副作用がなく、Running を返さない）
class DecoratorOptimizer {
 public:
  explicit DecoratorOptimizer(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<ir::Node> optimize(std::unique_ptr<ir::Decorator> node) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::builder

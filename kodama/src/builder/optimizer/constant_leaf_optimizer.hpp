#pragma once
#include <memory>

#include "builder/component_registry.hpp"
#include "builder/ir/node.hpp"

namespace kodama::builder {

// 組み込みの AlwaysSuccess / AlwaysFailure を、同じ Status を返す定数にする。
// 副作用がなく、いつも同じ Status を返す純粋な葉なので。ユーザーが同じ名前で登録し直したものはそのまま
class ConstantLeafOptimizer {
 public:
  explicit ConstantLeafOptimizer(const ComponentRegistry& registry) : registry_(registry) {}

  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;

 private:
  const ComponentRegistry& registry_;
};

}  // namespace kodama::builder

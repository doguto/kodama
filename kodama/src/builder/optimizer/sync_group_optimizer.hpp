#pragma once
#include <memory>

#include "builder/component_registry.hpp"
#include "builder/ir/node.hpp"

namespace kodama::builder {

// Sequence・Fallback の中で隣り合う、すぐ終わる子（SyncAction・Script・定数）を SyncSequence・SyncFallback にまとめる。
// まとめたノードは子を strand に積まず、その場で順に tick するので、子ごとの出入りがなくなる。
// 子が全部すぐ終わるなら、そのノード自体を置き換える。子から親へたどるので、まとめたものは親でもすぐ終わる子として扱う
class SyncGroupOptimizer {
 public:
  explicit SyncGroupOptimizer(const ComponentRegistry& registry) : registry_(registry) {}

  void optimize(std::unique_ptr<ir::Node>& node) const;

 private:
  bool is_sync(const ir::Node& node) const;

  const ComponentRegistry& registry_;
};

}  // namespace kodama::builder

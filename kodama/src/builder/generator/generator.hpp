#pragma once
#include <memory>

#include "builder/component_registry.hpp"
#include "builder/ir/tree.hpp"
#include "kodama/tree.hpp"

namespace kodama::builder {

// 入口のツリーから実行用の Tree を作る。IR は読むだけで書き換えない
class Generator {
 public:
  explicit Generator(const ComponentRegistry& registry) : registry_(registry) {}

  std::unique_ptr<Tree> generate(const ir::Tree& tree, std::shared_ptr<Blackboard> blackboard) const;

 private:
  const ComponentRegistry& registry_;
};

}  // namespace kodama::builder

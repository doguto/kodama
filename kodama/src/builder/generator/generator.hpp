#pragma once
#include <memory>

#include "builder/catalog.hpp"
#include "builder/ir.hpp"
#include "kodama/tree.hpp"

namespace kodama::builder {

// 入口のツリーから実行用の Tree を作る。IR は読むだけで書き換えない
class Generator {
 public:
  explicit Generator(const NodeCatalog& catalog) : catalog_(catalog) {}

  std::unique_ptr<Tree> generate(const ir::Module& module, std::shared_ptr<Blackboard> blackboard) const;

 private:
  const NodeCatalog& catalog_;
};

}  // namespace kodama::builder

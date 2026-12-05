#pragma once
#include "compiler/catalog.hpp"
#include "compiler/ir.hpp"
#include "kodama/blackboard/blackboard.hpp"

namespace kodama::optimizer {

// ツリー1本を受け持つ。木は NodeOptimizer で組み立て直し、スロットは SlotLayoutOptimizer で並べる
class TreeOptimizer {
 public:
  TreeOptimizer(const NodeCatalog& catalog, const Blackboard& blackboard) : catalog_(catalog), blackboard_(blackboard) {}

  void optimize(ir::Tree& tree) const;

 private:
  const NodeCatalog& catalog_;
  const Blackboard& blackboard_;
};

}  // namespace kodama::optimizer

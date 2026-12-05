#pragma once
#include "compiler/ir.hpp"
#include "kodama/blackboard/blackboard.hpp"

namespace kodama::optimizer {

// ツリーのキーのうち、Blackboard にまだ無いものを1つの連続した領域にまとめる（ir::Tree::slot_layout）。
// Generator はこの並びでスロットを一括で確保する。設定しなければ1つずつ確保する
class SlotLayoutOptimizer {
 public:
  explicit SlotLayoutOptimizer(const Blackboard& blackboard) : blackboard_(blackboard) {}

  void optimize(ir::Tree& tree) const;

 private:
  const Blackboard& blackboard_;
};

}  // namespace kodama::optimizer

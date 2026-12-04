#pragma once
#include "compiler/optimizer/optimizer.hpp"
#include "kodama/blackboard/blackboard.hpp"

namespace kodama {

// 入口のツリーのキーのうち、Blackboard にまだ無いものを1つの連続した領域にまとめる
class SlotLayout final : public Pass {
 public:
  explicit SlotLayout(const Blackboard& blackboard) : blackboard_(blackboard) {}

  void run(ir::Module& module) override;

 private:
  const Blackboard& blackboard_;
};

}  // namespace kodama

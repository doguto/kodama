#pragma once
#include <memory>
#include <vector>

#include "compiler/ir.hpp"
#include "kodama/blackboard/blackboard.hpp"

namespace kodama {

// どのパスも外してよく、外しても実行結果は変わらない
class Pass {
 public:
  virtual ~Pass() = default;
  virtual void run(ir::Module& module) = 0;
};

class Optimizer {
 public:
  void add(std::unique_ptr<Pass> pass) { passes_.push_back(std::move(pass)); }

  void run(ir::Module& module) {
    for (auto& pass : passes_) pass->run(module);
  }

 private:
  std::vector<std::unique_ptr<Pass>> passes_;
};

// 入口のツリーのキーのうち、Blackboard にまだ無いものを1つの連続した領域にまとめる
class SlotLayout final : public Pass {
 public:
  explicit SlotLayout(const Blackboard& blackboard) : blackboard_(blackboard) {}

  void run(ir::Module& module) override;

 private:
  const Blackboard& blackboard_;
};

}  // namespace kodama

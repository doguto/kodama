#pragma once
#include <memory>
#include <vector>

#include "compiler/ir.hpp"

namespace kodama {

// ir::Module をその場で書き換える。どのパスも外してよく、外しても実行結果は変わらない
class Pass {
 public:
  virtual ~Pass() = default;
  virtual void run(ir::Module& module) = 0;
};

// パスを追加した順に実行する
class Optimizer {
 public:
  void add(std::unique_ptr<Pass> pass) { passes_.push_back(std::move(pass)); }

  void run(ir::Module& module) {
    for (auto& pass : passes_) pass->run(module);
  }

 private:
  std::vector<std::unique_ptr<Pass>> passes_;
};

}  // namespace kodama

#pragma once
#include <cstdint>

#include "kodama/runtime/decorator.hpp"

namespace kodama::builtin {

// 子が Success の間、limit 回まで子に入り直す。limit が負なら無限
class RepeatNode final : public Decorator {
 public:
  explicit RepeatNode(const int32_t limit) : limit_(limit) {}

  NodeResult tick() override;
  NodeResult next(Status child_status) override;

 private:
  int32_t limit_;
  int64_t count_ = 0;
};

}  // namespace kodama::builtin

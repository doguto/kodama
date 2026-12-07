#pragma once
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

// 子が Success の間、limit 回まで子に入り直す。limit が負なら無限
class RepeatNode final : public Node {
 public:
  RepeatNode(const uint32_t child, const int32_t limit) : child_(child), limit_(limit) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
  int32_t limit_;
  int64_t count_ = 0;
};

}  // namespace kodama::builtin

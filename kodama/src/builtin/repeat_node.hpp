#pragma once
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

// Repeat は Success の間、Retry は Failure の間、子に入り直す
class RepeatNode final : public Node {
 public:
  RepeatNode(uint32_t child, bool is_repeat, int32_t limit) : child_(child), is_repeat_(is_repeat), limit_(limit) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
  bool is_repeat_;
  int32_t limit_;
  int64_t count_ = 0;
};

}  // namespace kodama::builtin

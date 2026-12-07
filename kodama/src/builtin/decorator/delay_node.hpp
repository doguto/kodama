#pragma once
#include <chrono>
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

// 期限まで先端で待ってから子に入る
class DelayNode final : public Node {
 public:
  DelayNode(const uint32_t child, const int32_t milliseconds) : child_(child), duration_(milliseconds) {}

  NodeResult tick(Context& context) override;
  void halt() override;

 private:
  uint32_t child_;
  std::chrono::milliseconds duration_;
  Clock::time_point deadline_{};
  bool waiting_ = false;
};

}  // namespace kodama::builtin

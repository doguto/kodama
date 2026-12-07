#pragma once
#include <chrono>
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

// 期限を過ぎたら子を halt して Failure
class TimeoutNode final : public Node {
 public:
  TimeoutNode(uint32_t child, int32_t milliseconds);

  NodeResult tick(Context& context) override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  uint32_t child_;
  std::chrono::milliseconds duration_;
  Clock::time_point deadline_{};
  bool active_ = false;
};

}  // namespace kodama::builtin

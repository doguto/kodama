#pragma once
#include <chrono>
#include <cstdint>

#include "kodama/detail/runtime/checkpoint_node.hpp"

namespace kodama::builtin {

// 期限を過ぎたら子を halt して Failure
class TimeoutNode final : public CheckpointNode {
 public:
  TimeoutNode(uint32_t child, int32_t milliseconds);

  NodeResult tick() override;
  Status check() override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
  std::chrono::milliseconds duration_;
  Clock::time_point deadline_{};
};

}  // namespace kodama::builtin

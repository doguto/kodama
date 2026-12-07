#pragma once
#include <chrono>
#include <cstdint>

#include "kodama/runtime/decorator.hpp"

namespace kodama::builtin {

// 期限を過ぎたら子を halt して Failure
class TimeoutNode final : public Decorator {
 public:
  explicit TimeoutNode(int32_t milliseconds);

  NodeResult tick() override;
  Status check() override;
  NodeResult next(Status child_status) override;

 private:
  std::chrono::milliseconds duration_;
  Clock::time_point deadline_{};
};

}  // namespace kodama::builtin

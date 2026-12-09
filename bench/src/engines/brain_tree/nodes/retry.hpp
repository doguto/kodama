#pragma once
#include <BrainTree.h>

#include <cstdint>

#include "engines/brain_tree/nodes/interruption.hpp"

namespace brain_tree_engine {

// BrainTree にない Retry. 子が Failure なら、同じ tick のうちに attempts 回まで試す（BT.CPP の RetryUntilSuccessful）
struct Retry : BrainTree::Decorator {
  Retry(int64_t attempts, const uint64_t* tick) : attempts(attempts), interruption(tick) {}
  int64_t attempts;
  Interruption interruption;
  int64_t tried = 0;

  void initialize() override { tried = 0; }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    while (tried < attempts) {
      const Status status = child->tick();
      if (status != Status::Failure) return status;
      tried++;
    }
    return Status::Failure;
  }
};

}  // namespace brain_tree_engine

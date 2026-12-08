#pragma once
#include <BrainTree.h>

#include <chrono>
#include <cstdint>

#include "engines/brain_tree/nodes/interruption.hpp"

namespace brain_tree_engine {

// BrainTree にない Timeout. 入ってから milliseconds を過ぎたら Failure
struct Timeout : BrainTree::Decorator {
  Timeout(int64_t milliseconds, const uint64_t* tick) : duration(milliseconds), interruption(tick) {}
  std::chrono::milliseconds duration;
  Interruption interruption;
  std::chrono::steady_clock::time_point started_at;

  void initialize() override { started_at = std::chrono::steady_clock::now(); }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    if (std::chrono::steady_clock::now() - started_at > duration) return Status::Failure;
    return child->tick();
  }
};

}  // namespace brain_tree_engine

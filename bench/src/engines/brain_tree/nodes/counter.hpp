#pragma once
#include <BrainTree.h>

#include <cstdint>

#include "engines/brain_tree/nodes/interruption.hpp"

namespace brain_tree_engine {

// 入ってから limit 回目の tick で Success
struct Counter : BrainTree::Leaf {
  Counter(int64_t limit, const uint64_t* tick) : limit(limit), interruption(tick) {}
  int64_t limit;
  Interruption interruption;
  int64_t count = 0;

  void initialize() override { count = 0; }

  Status update() override {
    if (interruption.resumed_after_gap()) count = 0;
    return ++count >= limit ? Status::Success : Status::Running;
  }
};

}  // namespace brain_tree_engine

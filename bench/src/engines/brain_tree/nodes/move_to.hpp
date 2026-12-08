#pragma once
#include <BrainTree.h>

#include <cstdint>
#include <string>

#include "engines/brain_tree/nodes/interruption.hpp"

namespace brain_tree_engine {

// goal へ ticks tick かけて移動する
struct MoveTo : BrainTree::Leaf {
  MoveTo(std::string goal, int64_t ticks, const uint64_t* tick) : goal(std::move(goal)), ticks(ticks), interruption(tick) {}
  std::string goal;
  int64_t ticks;
  Interruption interruption;
  std::string target;
  int64_t elapsed = 0;

  void initialize() override {
    target = goal;
    elapsed = 0;
  }

  Status update() override {
    if (interruption.resumed_after_gap()) initialize();
    return ++elapsed >= ticks ? Status::Success : Status::Running;
  }
};

}  // namespace brain_tree_engine

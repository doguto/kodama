#pragma once
#include <BrainTree.h>

#include <cstdint>

namespace brain_tree_engine {

// Retry を通るように、1回おきに失敗する
struct Grasp : BrainTree::Leaf {
  explicit Grasp(BrainTree::Blackboard::Ptr blackboard) : Leaf(std::move(blackboard)) {}
  int64_t attempts = 0;

  Status update() override {
    if (++attempts % 2 == 1) return Status::Failure;
    blackboard->setInt("holding", 1);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine

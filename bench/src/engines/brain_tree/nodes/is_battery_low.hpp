#pragma once
#include <BrainTree.h>

#include <string>

namespace brain_tree_engine {

struct IsBatteryLow : BrainTree::Leaf {
  IsBatteryLow(BrainTree::Blackboard::Ptr blackboard, int threshold) : Leaf(std::move(blackboard)), threshold(threshold) {}
  int threshold;

  Status update() override { return blackboard->getInt("battery") < threshold ? Status::Success : Status::Failure; }
};

}  // namespace brain_tree_engine

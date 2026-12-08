#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

// battery が target になるまで charging を立てる. 電池を増やすのはベンチマーク側
struct Charge : BrainTree::Leaf {
  Charge(BrainTree::Blackboard::Ptr blackboard, int target) : Leaf(std::move(blackboard)), target(target) {}
  int target;

  Status update() override {
    const bool done = blackboard->getInt("battery") >= target;
    blackboard->setInt("charging", done ? 0 : 1);
    return done ? Status::Success : Status::Running;
  }
};

}  // namespace brain_tree_engine

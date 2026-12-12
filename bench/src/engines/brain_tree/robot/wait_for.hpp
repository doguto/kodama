#pragma once
#include <BrainTree.h>

#include <string>
#include <utility>

namespace brain_tree_engine::robot {

// センサの値が立つまで待つ
struct WaitFor : BrainTree::Leaf {
  WaitFor(BrainTree::Blackboard::Ptr blackboard, std::string signal) : Leaf(std::move(blackboard)), signal(std::move(signal)) {}
  std::string signal;

  Status update() override { return blackboard->getBool(signal) ? Status::Success : Status::Running; }
};

}  // namespace brain_tree_engine::robot

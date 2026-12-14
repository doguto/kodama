#pragma once
#include <BrainTree.h>

#include <string>
#include <utility>

namespace brain_tree_engine::robot {

// センサの値が value（既定は true）になるまで待つ
struct WaitFor : BrainTree::Leaf {
  WaitFor(BrainTree::Blackboard::Ptr blackboard, std::string signal, bool value = true)
      : Leaf(std::move(blackboard)), signal(std::move(signal)), value(value) {}
  std::string signal;
  bool value;

  Status update() override { return blackboard->getBool(signal) == value ? Status::Success : Status::Running; }
};

}  // namespace brain_tree_engine::robot

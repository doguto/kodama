#pragma once
#include <BrainTree.h>

#include <string>

namespace brain_tree_engine {

struct WriteInteger : BrainTree::Leaf {
  WriteInteger(BrainTree::Blackboard::Ptr blackboard, std::string out) : Leaf(std::move(blackboard)), out(std::move(out)) {}
  std::string out;
  int count = 0;

  Status update() override {
    blackboard->setInt(out, ++count);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine

#pragma once
#include <BrainTree.h>

#include <string>

namespace brain_tree_engine {

struct IsPositive : BrainTree::Leaf {
  IsPositive(BrainTree::Blackboard::Ptr blackboard, std::string key) : Leaf(std::move(blackboard)), key(std::move(key)) {}
  std::string key;

  Status update() override { return blackboard->getInt(key) > 0 ? Status::Success : Status::Failure; }
};

}  // namespace brain_tree_engine

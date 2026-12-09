#pragma once
#include <BrainTree.h>

#include <string>

#include "common/alloc_counter.hpp"

namespace brain_tree_engine {

struct ReadInteger : BrainTree::Leaf {
  ReadInteger(BrainTree::Blackboard::Ptr blackboard, std::string in) : Leaf(std::move(blackboard)), in(std::move(in)) {}
  std::string in;

  Status update() override {
    global_sink += blackboard->getInt(in);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine

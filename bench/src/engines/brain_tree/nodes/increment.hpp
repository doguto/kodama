#pragma once
#include <BrainTree.h>

#include <string>
#include <utility>

namespace brain_tree_engine {

// kodama・BT.CPP の Script "x += 1" に当たる. BrainTree にはスクリプトがないので C++ で書く
struct Increment : BrainTree::Leaf {
  Increment(BrainTree::Blackboard::Ptr blackboard, std::string key) : Leaf(std::move(blackboard)), key(std::move(key)) {}
  std::string key;

  Status update() override {
    blackboard->setInt(key, blackboard->getInt(key) + 1);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine

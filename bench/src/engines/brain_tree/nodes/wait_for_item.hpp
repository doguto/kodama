#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

struct WaitForItem : BrainTree::Leaf {
  explicit WaitForItem(BrainTree::Blackboard::Ptr blackboard) : Leaf(std::move(blackboard)) {}

  Status update() override { return blackboard->getInt("item_visible") > 0 ? Status::Success : Status::Running; }
};

}  // namespace brain_tree_engine

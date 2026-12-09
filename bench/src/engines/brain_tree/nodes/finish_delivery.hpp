#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

// kodama・BT.CPP の Script "holding = 0; delivered += 1" に当たる
struct FinishDelivery : BrainTree::Leaf {
  explicit FinishDelivery(BrainTree::Blackboard::Ptr blackboard) : Leaf(std::move(blackboard)) {}

  Status update() override {
    blackboard->setInt("holding", 0);
    blackboard->setInt("delivered", blackboard->getInt("delivered") + 1);
    return Status::Success;
  }
};

}  // namespace brain_tree_engine

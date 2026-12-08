#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

// BrainTree にない、毎 tick 先頭の子から評価し直す Sequence（BT.CPP の ReactiveSequence）
struct ReactiveSequence : BrainTree::Composite {
  Status update() override {
    for (auto& child : children) {
      const Status status = child->tick();
      if (status != Status::Success) return status;
    }
    return Status::Success;
  }
};

}  // namespace brain_tree_engine

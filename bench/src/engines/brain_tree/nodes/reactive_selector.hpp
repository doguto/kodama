#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

// BrainTree にない、毎 tick 先頭の子から評価し直す Selector（BT.CPP の ReactiveFallback）
struct ReactiveSelector : BrainTree::Composite {
  Status update() override {
    for (auto& child : children) {
      const Status status = child->tick();
      if (status != Status::Failure) return status;
    }
    return Status::Failure;
  }
};

}  // namespace brain_tree_engine

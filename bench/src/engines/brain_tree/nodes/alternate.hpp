#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

// Success と Failure を交互に返す
struct Alternate : BrainTree::Leaf {
  bool succeeded = false;

  Status update() override { return (succeeded = !succeeded) ? Status::Success : Status::Failure; }
};

}  // namespace brain_tree_engine

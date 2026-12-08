#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

struct Noop : BrainTree::Leaf {
  Status update() override { return Status::Success; }
};

}  // namespace brain_tree_engine

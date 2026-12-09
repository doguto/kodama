#pragma once
#include <BrainTree.h>

namespace brain_tree_engine {

struct Running : BrainTree::Leaf {
  Status update() override { return Status::Running; }
};

}  // namespace brain_tree_engine

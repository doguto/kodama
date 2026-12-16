#pragma once
#include <BrainTree.h>

#include <vector>

namespace brain_tree_engine {

// BrainTree にない ParallelAll. 子を同時に進め、終わった子は飛ばし、全部が Success なら Success.
// BrainTree の ParallelSequence は終わった子も毎 tick tick し直すので、移動のゴールを送り直してしまう
struct ParallelAll : BrainTree::Composite {
  std::vector<bool> finished;

  void initialize() override { finished.assign(children.size(), false); }

  Status update() override {
    bool all_finished = true;
    for (std::size_t index = 0; index < children.size(); index++) {
      if (finished[index]) continue;
      const Status status = children[index]->tick();
      if (status == Status::Failure) return Status::Failure;
      if (status == Status::Success) {
        finished[index] = true;
      } else {
        all_finished = false;
      }
    }
    return all_finished ? Status::Success : Status::Running;
  }
};

}  // namespace brain_tree_engine

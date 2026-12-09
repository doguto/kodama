#pragma once
#include <BrainTree.h>

#include <cstdint>

#include "engines/brain_tree/nodes/interruption.hpp"

namespace brain_tree_engine {

// BrainTree には halt がなく、中断された Sequence・Selector は途中の子を指したまま残る.
// 前の tick に tick されていなければ、最初の子からやり直す
template <class Composite>
struct RestartAfterInterruption : Composite {
  explicit RestartAfterInterruption(const uint64_t* tick) : interruption(tick) {}
  Interruption interruption;

  BrainTree::Node::Status update() override {
    if (interruption.resumed_after_gap()) this->initialize();
    return Composite::update();
  }
};

}  // namespace brain_tree_engine

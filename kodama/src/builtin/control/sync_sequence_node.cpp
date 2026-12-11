#include "builtin/control/sync_sequence_node.hpp"

namespace kodama::builtin {

NodeResult SyncSequenceNode::tick() {
  // 子の tick() をまたいで children_ を読み直さないよう、手元に取る
  Node* const* const first = children_.data();
  Node* const* const last = first + children_.size();
  Node* const* child = first + resume_;

  try {
    for (; child != last; ++child) {
      if ((*child)->tick().status == stop_) {
        resume_ = 0;
        return done(stop_);
      }
    }
  } catch (...) {
    resume_ = static_cast<uint32_t>(child - first);
    throw;
  }

  resume_ = 0;
  return done(stop_ == Status::Failure ? Status::Success : Status::Failure);
}

void SyncSequenceNode::halt() {
  children_[resume_]->halt();
  resume_ = 0;
}

}  // namespace kodama::builtin

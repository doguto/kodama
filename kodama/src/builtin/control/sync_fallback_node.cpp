#include "builtin/control/sync_fallback_node.hpp"

namespace kodama::builtin {

NodeResult SyncFallbackNode::tick() {
  // 子の tick() をまたいで children_ を読み直さないよう、手元に取る
  Node* const* const first = children_.data();
  Node* const* const last = first + children_.size();
  Node* const* child = first + resume_;

  try {
    for (; child != last; ++child) {
      if ((*child)->tick().status == Status::Success) {
        resume_ = 0;
        return done(Status::Success);
      }
    }
  } catch (...) {
    resume_ = static_cast<uint32_t>(child - first);
    throw;
  }

  resume_ = 0;
  return done(Status::Failure);
}

void SyncFallbackNode::halt() {
  children_[resume_]->halt();
  resume_ = 0;
}

}  // namespace kodama::builtin

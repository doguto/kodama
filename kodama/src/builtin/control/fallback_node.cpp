#include "builtin/control/fallback_node.hpp"

namespace kodama::builtin {

FallbackNode::FallbackNode(std::vector<uint32_t> children) : children_(std::move(children)) {}

NodeResult FallbackNode::tick(Context&) {
  if (children_.empty()) return done(Status::Failure);
  return running_child(children_[position_]);
}

NodeResult FallbackNode::next(const Status child_status) {
  if (child_status == Status::Success) {
    position_ = 0;
    return done(Status::Success);
  }

  if (++position_ < children_.size()) return running_child(children_[position_]);

  position_ = 0;
  return done(Status::Failure);
}

void FallbackNode::halt() { position_ = 0; }

}  // namespace kodama::builtin

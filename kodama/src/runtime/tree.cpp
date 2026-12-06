#include "kodama/tree.hpp"

#include "runtime/node.hpp"

namespace kodama {

Tree::Tree(std::shared_ptr<const TreeDefinition> definition, std::shared_ptr<Blackboard> blackboard)
    : definition_(std::move(definition)),
      blackboard_(std::move(blackboard)),
      status_(definition_->size(), Status::Idle),
      main_(*this, 0) {}

// runtime::Node はここでだけ完全型になる
Tree::~Tree() = default;

void Tree::set_status(const uint32_t index, const Status status) {
  if (tracer_ && status_[index] != status) tracer_->on_status(index, status_[index], status, context_);
  status_[index] = status;
}

}  // namespace kodama

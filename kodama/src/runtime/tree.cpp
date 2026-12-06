#include "kodama/tree.hpp"

namespace kodama {

Tree::Tree(std::shared_ptr<const TreeDefinition> definition, std::shared_ptr<Blackboard> blackboard)
    : definition_(std::move(definition)),
      blackboard_(std::move(blackboard)),
      status_(definition_->size(), Status::Idle),
      main_(*this) {}

void Tree::initialize() { main_.start(0); }

void Tree::halt() { main_.halt(); }

bool Tree::sleep(const std::chrono::microseconds duration) { return waker_.sleep(duration); }

void Tree::wake() { waker_.wake(); }

size_t Tree::size() const { return definition_->size(); }

const std::vector<uint32_t>& Tree::running_path() const { return main_.path(); }

void Tree::set_clock(const Context::ClockFunction function, void* argument) { context_.set_clock(function, argument); }

void Tree::set_status(const uint32_t index, const Status status) {
  if (tracer_ && status_[index] != status) tracer_->on_status(index, status_[index], status, context_);
  status_[index] = status;
}

}  // namespace kodama

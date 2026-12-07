#include "kodama/runtime/decorator.hpp"

namespace kodama {

Status Child::tick() const {
  if (!strand_.is_running()) strand_.set_root_node(root_);
  return strand_.tick();
}

void Child::halt() const { strand_.halt(); }

bool Child::running() const { return strand_.is_running(); }

void Decorator::attach(Tree& tree, const uint32_t child) {
  strand_.emplace(tree);
  child_ = child;
}

NodeResult Decorator::tick(Context& context) {
  if (!running_) {
    on_start(context);
    running_ = true;
  }

  Child child(*strand_, child_);
  const Status status = on_tick(context, child);
  if (status == Status::Running) return stay();

  running_ = false;
  strand_->halt();
  return done(status);
}

void Decorator::halt() {
  strand_->halt();
  if (!running_) return;
  running_ = false;
  on_halt();
}

}  // namespace kodama

#include "kodama/runtime/action.hpp"

namespace kodama {

NodeResult Action::tick(Context& context) {
  if (!running_) {
    on_start(context);
    running_ = true;
  }

  const Status status = on_tick(context);
  if (status == Status::Running) return stay();

  running_ = false;
  return done(status);
}

void Action::halt() {
  if (!running_) return;
  running_ = false;
  on_halt();
}

}  // namespace kodama

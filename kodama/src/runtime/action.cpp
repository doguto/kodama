#include "kodama/runtime/action.hpp"

namespace kodama {

NodeResult Action::tick() {
  if (!running_) {
    on_start();
    running_ = true;
  }

  const Status status = on_tick();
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

#include "builtin/action/sleep_action.hpp"

#include <chrono>

namespace kodama::builtin {

void SleepAction::on_start(Context& context) {
  until_ = context.now() + std::chrono::milliseconds(*milliseconds_);
}

Status SleepAction::on_tick(Context& context) {
  return context.now() < until_ ? Status::Running : Status::Success;
}

}  // namespace kodama::builtin

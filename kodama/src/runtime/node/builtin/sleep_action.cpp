#include "runtime/node/builtin/sleep_action.hpp"

#include <chrono>

namespace kodama::runtime {

void SleepAction::on_start(Context& context) { until_ = context.now() + std::chrono::milliseconds(*milliseconds_); }

Status SleepAction::on_tick(Context& context) { return context.now() < until_ ? Status::Running : Status::Success; }

}  // namespace kodama::runtime

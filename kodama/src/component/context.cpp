#include "kodama/component/context.hpp"

namespace kodama {

Clock::time_point Context::now() {
  if (!has_now_) {
    now_ = clock_ ? clock_(clock_argument_) : Clock::now();
    has_now_ = true;
  }
  return now_;
}

void Context::set_clock(const ClockFunction function, void* argument) {
  clock_ = function;
  clock_argument_ = argument;
}

}  // namespace kodama

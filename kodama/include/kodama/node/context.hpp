#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama {

// Per-tick context passed to Leaf::tick().
struct Ctx {
  // Clock is read lazily: at most once per tick, and only if someone asks.
  Clock::time_point now() {
    if (!has_now_) { now_ = Clock::now(); has_now_ = true; }
    return now_;
  }
  uint64_t tick = 0;
  void new_tick() { has_now_ = false; ++tick; }

 private:
  Clock::time_point now_{};
  bool has_now_ = false;
};

}  // namespace kodama

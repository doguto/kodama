#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama {

struct Ctx {
  // 時計は要求されたときだけ、tick ごとに最大1回読む。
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

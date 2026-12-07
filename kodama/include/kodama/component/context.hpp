#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama {

struct Context {
  using ClockFunction = Clock::time_point (*)(void*);

  // 時計の読み出しは高いので、要求されたときだけ tick ごとに最大1回読む
  Clock::time_point now();

  // シミュレーション・ベンチ用の仮想時計に差し替える
  void set_clock(ClockFunction function, void* argument);

  uint64_t tick = 0;

  // hpp: 毎 tick 呼ばれる
  void reset_tick_context() {
    has_now_ = false;
    ++tick;
  }

 private:
  Clock::time_point now_{};
  bool has_now_ = false;
  ClockFunction clock_ = nullptr;
  void* clock_argument_ = nullptr;
};

}  // namespace kodama

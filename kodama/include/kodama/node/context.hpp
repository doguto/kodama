#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"

namespace kodama {

struct Ctx {
  using ClockFn = Clock::time_point (*)(void*);
  // 時計は要求されたときだけ、tick ごとに最大1回読む。
  Clock::time_point now() {
    if (!has_now_) {
      now_ = clock_ ? clock_(clock_arg_) : Clock::now();
      has_now_ = true;
    }
    return now_;
  }
  // 時刻の取得を差し替える（シミュレーション・ベンチ用の仮想時計）
  void set_clock(ClockFn f, void* arg) {
    clock_ = f;
    clock_arg_ = arg;
  }
  uint64_t tick = 0;
  void new_tick() { has_now_ = false; ++tick; }

 private:
  Clock::time_point now_{};
  bool has_now_ = false;
  ClockFn clock_ = nullptr;
  void* clock_arg_ = nullptr;
};

}  // namespace kodama

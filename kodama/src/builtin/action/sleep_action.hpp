#pragma once
#include "kodama/component/port.hpp"
#include "kodama/core/status.hpp"
#include "kodama/runtime/action.hpp"

namespace kodama::builtin {

// Sleep milliseconds（Wait は別名）。登録しなくても使える Action。スレッドを使わず、時刻の比較だけで待つ
class SleepAction final : public Action {
 public:
  void on_start(Context& context) override;
  Status on_tick(Context& context) override;

 private:
  In<int> milliseconds_{this, "milliseconds"};
  Clock::time_point until_{};
};

}  // namespace kodama::builtin

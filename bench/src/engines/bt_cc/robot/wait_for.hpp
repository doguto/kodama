#pragma once
#include <bt.h>

namespace bt_cc_engine::robot {

// センサの値が value（既定は true）になるまで待つ
struct WaitFor : bt::ActionNode {
  explicit WaitFor(const bool* signal, bool value = true) : signal(*signal), value(value) {}
  const bool& signal;
  bool value;

  bt::Status Update(const bt::Context&) override { return signal == value ? bt::Status::SUCCESS : bt::Status::RUNNING; }
};

}  // namespace bt_cc_engine::robot

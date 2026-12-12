#pragma once
#include <bt.h>

namespace bt_cc_engine::robot {

// センサの値が立つまで待つ
struct WaitFor : bt::ActionNode {
  explicit WaitFor(const bool* signal) : signal(*signal) {}
  const bool& signal;

  bt::Status Update(const bt::Context&) override { return signal ? bt::Status::SUCCESS : bt::Status::RUNNING; }
};

}  // namespace bt_cc_engine::robot

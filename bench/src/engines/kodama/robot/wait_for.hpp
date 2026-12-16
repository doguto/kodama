#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine::robot {

// センサの値が value（既定は true）になるまで待つ
struct WaitFor : Action {
  In<bool> signal{this, "signal"};
  In<bool> value{this, "value", true};

  Status on_tick() override { return *signal == *value ? Status::Success : Status::Running; }
};

}  // namespace kodama_engine::robot

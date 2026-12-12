#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine::robot {

// センサの値が立つまで待つ
struct WaitFor : Action {
  In<bool> signal{this, "signal"};

  Status on_tick() override { return *signal ? Status::Success : Status::Running; }
};

}  // namespace kodama_engine::robot

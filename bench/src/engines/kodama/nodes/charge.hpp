#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

// battery が target になるまで charging を立てる。電池を増やすのはベンチマーク側
struct Charge : Action {
  In<int64_t> battery{this, "battery"};
  In<int64_t> target{this, "target"};
  Out<int64_t> charging{this, "charging"};

  Status on_tick() override {
    const bool done = *battery >= *target;
    charging.set(done ? 0 : 1);
    return done ? Status::Success : Status::Running;
  }

  void on_halt() override { charging.set(0); }
};

}  // namespace kodama_engine

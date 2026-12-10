#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

#include "common/alloc_counter.hpp"

using namespace kodama;

namespace kodama_engine {

// 入力 value を毎 tick 読み、Running を返し続ける
struct Observe : Action {
  In<int64_t> value{this, "value"};

  Status on_tick() override {
    global_sink = global_sink + *value;
    return Status::Running;
  }
};

}  // namespace kodama_engine

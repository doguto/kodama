#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

#include "common/alloc_counter.hpp"

using namespace kodama;

namespace kodama_engine {

struct ReadInteger : Action {
  In<int64_t> in{this, "in"};

  Status on_tick(Context&) override {
    global_sink += *in;
    return Status::Success;
  }
};

}  // namespace kodama_engine

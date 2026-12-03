#pragma once
#include <kodama/kodama.hpp>

#include "common/alloc_counter.hpp"

using namespace kodama;

namespace kodama_engine {

struct Noop : Leaf {
  Noop(Binder&) {}

  Status tick(Context&) override {
    global_sink = global_sink + 1;
    return Status::Success;
  }
};

}  // namespace kodama_engine

#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct WriteInteger : Action {
  Out<int64_t> out{this, "out"};
  int64_t count = 0;

  Status on_tick(Context&) override {
    out.set(++count);
    return Status::Success;
  }
};

}  // namespace kodama_engine

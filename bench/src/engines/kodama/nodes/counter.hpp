#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct Counter : Action {
  In<int64_t> limit{this, "limit"};
  int64_t count = 0;

  void start(Context&) override { count = 0; }

  Status tick(Context&) override {
    count++;
    return count >= *limit ? Status::Success : Status::Running;
  }
};

}  // namespace kodama_engine

#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct Counter : Leaf {
  In<int64_t> limit;
  int64_t count = 0;

  Counter(Binder& binder) : limit(binder.in<int64_t>("limit")) {}

  void start(Context&) override { count = 0; }

  Status tick(Context&) override {
    count++;
    return count >= *limit ? Status::Success : Status::Running;
  }
};

}  // namespace kodama_engine

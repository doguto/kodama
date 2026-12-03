#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

#include "common/alloc_counter.hpp"

using namespace kodama;

namespace kodama_engine {

struct ReadInteger : Leaf {
  In<int64_t> in;

  ReadInteger(Binder& binder) : in(binder.in<int64_t>("in")) {}

  Status tick(Context&) override {
    global_sink += *in;
    return Status::Success;
  }
};

}  // namespace kodama_engine

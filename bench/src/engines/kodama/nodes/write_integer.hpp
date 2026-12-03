#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct WriteInteger : Leaf {
  Out<int64_t> out;
  int64_t count = 0;

  WriteInteger(Binder& binder) : out(binder.out<int64_t>("out")) {}

  Status tick(Context&) override {
    out.set(++count);
    return Status::Success;
  }
};

}  // namespace kodama_engine

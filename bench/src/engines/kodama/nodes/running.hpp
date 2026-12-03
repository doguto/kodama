#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine {

struct Running : Leaf {
  Running(Binder&) {}

  Status tick(Context&) override { return Status::Running; }
};

}  // namespace kodama_engine

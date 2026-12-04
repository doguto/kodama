#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine {

struct Running : Leaf {
  Status tick(Context&) override { return Status::Running; }
};

}  // namespace kodama_engine

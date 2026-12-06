#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine {

struct Running : Action {
  Status tick(Context&) override { return Status::Running; }
};

}  // namespace kodama_engine

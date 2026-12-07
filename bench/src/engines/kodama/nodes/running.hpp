#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine {

struct Running : Action {
  Status on_tick() override { return Status::Running; }
};

}  // namespace kodama_engine

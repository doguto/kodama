#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct WaitForItem : Action {
  In<int64_t> visible{this, "visible"};

  Status on_tick() override { return *visible > 0 ? Status::Success : Status::Running; }
};

}  // namespace kodama_engine

#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

// Retry を通るように、1回おきに失敗する
struct Grasp : Action {
  Out<int64_t> holding{this, "holding"};
  int64_t attempts = 0;

  Status on_tick() override {
    if (++attempts % 2 == 1) return Status::Failure;
    holding.set(1);
    return Status::Success;
  }
};

}  // namespace kodama_engine

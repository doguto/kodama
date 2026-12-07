#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>
#include <string>

using namespace kodama;

namespace kodama_engine {

// goal へ ticks tick かけて移動する
struct MoveTo : Action {
  In<std::string> goal{this, "goal"};
  In<int64_t> ticks{this, "ticks"};
  std::string target;
  int64_t elapsed = 0;

  void on_start() override {
    target = *goal;
    elapsed = 0;
  }

  Status on_tick() override { return ++elapsed >= *ticks ? Status::Success : Status::Running; }
};

}  // namespace kodama_engine

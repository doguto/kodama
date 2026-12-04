#pragma once
#include <kodama/kodama.hpp>

using namespace kodama;

namespace kodama_engine {

struct Alternate : Leaf {
  bool succeeded = false;

  Status tick(Context&) override {
    succeeded = !succeeded;
    return succeeded ? Status::Success : Status::Failure;
  }
};

}  // namespace kodama_engine

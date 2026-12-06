#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct IsPositive : Condition {
  In<int64_t> value{this, "x"};

  bool evaluate(Context&) override { return *value > 0; }
};

}  // namespace kodama_engine

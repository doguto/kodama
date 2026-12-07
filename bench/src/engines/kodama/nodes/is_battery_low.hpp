#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct IsBatteryLow : Condition {
  In<int64_t> battery{this, "battery"};
  In<int64_t> threshold{this, "threshold"};

  bool evaluate() override { return *battery < *threshold; }
};

}  // namespace kodama_engine

#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

struct IsPositive : Leaf {
  In<int64_t> value;

  IsPositive(Binder& binder, bool pure) : value(binder.in<int64_t>("x")) { binder.set_pure(pure); }

  Status tick(Context&) override { return *value > 0 ? Status::Success : Status::Failure; }
};

}  // namespace kodama_engine

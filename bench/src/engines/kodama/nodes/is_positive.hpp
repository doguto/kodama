#pragma once
#include <kodama/kodama.hpp>

#include <cstdint>

using namespace kodama;

namespace kodama_engine {

// pure かどうかで Reactive のガードの扱いが変わるのを比べるため、両方を登録する
template <bool Pure>
struct IsPositive : Leaf {
  In<int64_t> value{this, "x"};

  IsPositive() { pure = Pure; }

  Status tick(Context&) override { return *value > 0 ? Status::Success : Status::Failure; }
};

}  // namespace kodama_engine

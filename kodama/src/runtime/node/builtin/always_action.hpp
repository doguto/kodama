#pragma once
#include "kodama/core/status.hpp"
#include "kodama/runtime/action.hpp"

namespace kodama::runtime {

// AlwaysSuccess / AlwaysFailure。登録しなくても使える Action。最適化すると定数になる
template <Status S>
class AlwaysAction final : public Action {
 public:
  Status on_tick(Context&) override { return S; }
};

}  // namespace kodama::runtime

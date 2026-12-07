#pragma once
#include "kodama/core/status.hpp"
#include "kodama/runtime/action.hpp"

namespace kodama::builtin {

class AlwaysSuccessAction final : public Action {
 public:
  Status on_tick() override { return Status::Success; }
};

}  // namespace kodama::builtin

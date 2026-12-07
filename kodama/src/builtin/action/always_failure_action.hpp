#pragma once
#include "kodama/core/status.hpp"
#include "kodama/runtime/action.hpp"

namespace kodama::builtin {

class AlwaysFailureAction final : public Action {
 public:
  Status on_tick() override { return Status::Failure; }
};

}  // namespace kodama::builtin

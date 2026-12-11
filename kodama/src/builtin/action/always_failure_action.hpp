#pragma once
#include "kodama/core/status.hpp"
#include "kodama/runtime/sync_action.hpp"

namespace kodama::builtin {

class AlwaysFailureAction final : public SyncAction {
 public:
  NodeResult tick() override { return done(Status::Failure); }
};

}  // namespace kodama::builtin

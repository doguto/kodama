#pragma once
#include "kodama/core/status.hpp"
#include "kodama/runtime/sync_action.hpp"

namespace kodama::builtin {

class AlwaysSuccessAction final : public SyncAction {
 public:
  NodeResult tick() override { return done(Status::Success); }
};

}  // namespace kodama::builtin

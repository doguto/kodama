#pragma once
#include "kodama/runtime/sync_action.hpp"

namespace kodama::builtin {

// 最適化でできた定数
class ConstantAction final : public SyncAction {
 public:
  explicit ConstantAction(const Status status) : status_(status) {}

  NodeResult tick() override { return done(status_); }

 private:
  Status status_;
};

}  // namespace kodama::builtin

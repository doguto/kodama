#pragma once
#include "kodama/runtime/action.hpp"

namespace kodama::builtin {

// 最適化でできた定数。Action の枠を使わない
class ConstantAction final : public Action {
 public:
  explicit ConstantAction(const Status status) : Action(detail::InstantAction{}), status_(status) {}

  Status on_tick() override { return status_; }

 private:
  Status status_;
};

}  // namespace kodama::builtin

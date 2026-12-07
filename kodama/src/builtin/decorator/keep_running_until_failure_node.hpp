#pragma once

#include "kodama/runtime/decorator.hpp"

namespace kodama::builtin {

// 子が Success なら先端に留まり、次の tick で子に入り直す
class KeepRunningUntilFailureNode final : public Decorator {
 public:
  NodeResult tick() override;
  NodeResult next(Status child_status) override;
};

}  // namespace kodama::builtin

#pragma once

#include "kodama/runtime/decorator.hpp"

namespace kodama::builtin {

class ForceFailureNode final : public Decorator {
 public:
  NodeResult tick() override;
  NodeResult next(Status child_status) override;
};

}  // namespace kodama::builtin

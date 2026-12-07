#pragma once
#include <cstddef>

#include "kodama/runtime/control.hpp"

namespace kodama::builtin {

class FallbackNode final : public Control {
 public:
  NodeResult tick() override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  size_t position_ = 0;
};

}  // namespace kodama::builtin

#pragma once
#include <cstddef>

#include "kodama/runtime/control.hpp"

namespace kodama::builtin {

// Sequence / SequenceWithMemory
class SequenceNode final : public Control {
 public:
  // SequenceWithMemory は失敗した子から入り直す
  explicit SequenceNode(const bool memory) : memory_(memory) {}

  NodeResult tick() override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  size_t position_ = 0;
  bool memory_;
};

}  // namespace kodama::builtin

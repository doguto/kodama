#pragma once
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

// 子が Success なら先端に留まり、次の tick で子に入り直す
class KeepRunningUntilFailureNode final : public Node {
 public:
  explicit KeepRunningUntilFailureNode(const uint32_t child) : child_(child) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
};

}  // namespace kodama::builtin

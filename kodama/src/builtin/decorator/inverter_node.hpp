#pragma once
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

class InverterNode final : public Node {
 public:
  explicit InverterNode(const uint32_t child) : child_(child) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
};

}  // namespace kodama::builtin

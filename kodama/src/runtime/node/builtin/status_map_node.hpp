#pragma once
#include <cstdint>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::runtime {

// Inverter / ForceSuccess / ForceFailure
class StatusMapNode final : public Node {
 public:
  StatusMapNode(uint32_t child, Status on_success, Status on_failure) : child_(child), on_success_(on_success), on_failure_(on_failure) {}

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;

 private:
  uint32_t child_;
  Status on_success_;
  Status on_failure_;
};

}  // namespace kodama::runtime

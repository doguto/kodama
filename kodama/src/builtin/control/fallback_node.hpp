#pragma once
#include <cstdint>
#include <vector>

#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

class FallbackNode final : public Node {
 public:
  explicit FallbackNode(std::vector<uint32_t> children);

  NodeResult tick(Context&) override;
  NodeResult next(Status child_status) override;
  void halt() override;

 private:
  std::vector<uint32_t> children_;
  size_t position_ = 0;
};

}  // namespace kodama::builtin

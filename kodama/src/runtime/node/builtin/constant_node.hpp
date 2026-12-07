#pragma once
#include "kodama/detail/runtime/node.hpp"

namespace kodama::runtime {

class ConstantNode final : public Node {
 public:
  explicit ConstantNode(Status status) : status_(status) {}

  NodeResult tick(Context&) override;

 private:
  Status status_;
};

}  // namespace kodama::runtime

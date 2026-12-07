#pragma once
#include "kodama/detail/runtime/node.hpp"

namespace kodama::builtin {

class ConstantNode final : public Node {
 public:
  explicit ConstantNode(const Status status) : status_(status) {}

  NodeResult tick(Context&) override;

 private:
  Status status_;
};

}  // namespace kodama::builtin

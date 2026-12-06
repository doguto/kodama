#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "script/compiler.hpp"

namespace kodama::runtime {

class IfNode final : public Node {
 public:
  IfNode(std::unique_ptr<script::BooleanExpression> condition, uint32_t child, Status otherwise)
      : condition_(std::move(condition)), child_(child), otherwise_(otherwise) {}

  NodeResult tick(Context&) override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  Status otherwise_;
};

}  // namespace kodama::runtime

#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

class IfNode final : public Node {
 public:
  IfNode(std::unique_ptr<script::BooleanExpression> condition, const uint32_t child, const Status otherwise)
      : condition_(std::move(condition)), child_(child), otherwise_(otherwise) {}

  NodeResult tick(Context&) override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t child_;
  Status otherwise_;
};

}  // namespace kodama::builtin

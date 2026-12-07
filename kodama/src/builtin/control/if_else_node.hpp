#pragma once
#include <cstdint>
#include <memory>

#include "kodama/detail/runtime/node.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

class IfElseNode final : public Node {
 public:
  IfElseNode(std::unique_ptr<script::BooleanExpression> condition, const uint32_t then_child, const uint32_t else_child)
      : condition_(std::move(condition)), then_child_(then_child), else_child_(else_child) {}

  NodeResult tick(Context&) override;

 private:
  std::unique_ptr<script::BooleanExpression> condition_;
  uint32_t then_child_;
  uint32_t else_child_;
};

}  // namespace kodama::builtin

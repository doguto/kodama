#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/detail/runtime/node.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

class SwitchNode final : public Node {
 public:
  SwitchNode(std::vector<std::unique_ptr<script::BooleanExpression>> cases, std::vector<uint32_t> children)
      : cases_(std::move(cases)), children_(std::move(children)) {}

  NodeResult tick(Context&) override;

 private:
  std::vector<std::unique_ptr<script::BooleanExpression>> cases_;
  std::vector<uint32_t> children_;
};

}  // namespace kodama::builtin

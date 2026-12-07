#pragma once
#include <memory>
#include <vector>

#include "kodama/detail/runtime/node.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

// Script。黒板のほかに作用しないので Action に数えない
class ScriptNode final : public Node {
 public:
  explicit ScriptNode(std::vector<std::unique_ptr<script::Assignment>> assignments) : assignments_(std::move(assignments)) {}

  NodeResult tick(Context&) override;

 private:
  std::vector<std::unique_ptr<script::Assignment>> assignments_;
};

}  // namespace kodama::builtin

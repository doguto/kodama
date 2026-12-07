#pragma once
#include <memory>
#include <vector>

#include "kodama/runtime/action.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

// Script。黒板のほかに作用せずすぐ終わるので、Action の枠を使わない
class ScriptAction final : public Action {
 public:
  explicit ScriptAction(std::vector<std::unique_ptr<script::Assignment>> assignments)
      : Action(detail::InstantAction{}), assignments_(std::move(assignments)) {}

  Status on_tick() override;

 private:
  std::vector<std::unique_ptr<script::Assignment>> assignments_;
};

}  // namespace kodama::builtin

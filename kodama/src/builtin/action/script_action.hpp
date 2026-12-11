#pragma once
#include <memory>
#include <vector>

#include "kodama/runtime/sync_action.hpp"
#include "script/evaluation.hpp"

namespace kodama::builtin {

class ScriptAction final : public SyncAction {
 public:
  explicit ScriptAction(std::vector<std::unique_ptr<script::Assignment>> assignments) : assignments_(std::move(assignments)) {}

  NodeResult tick() override;

 private:
  std::vector<std::unique_ptr<script::Assignment>> assignments_;
};

}  // namespace kodama::builtin

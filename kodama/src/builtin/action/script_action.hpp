#pragma once
#include <memory>
#include <vector>

#include "kodama/runtime/sync_action.hpp"
#include "script/evaluation/assigner.hpp"

namespace kodama::builtin {

class ScriptAction final : public SyncAction {
 public:
  explicit ScriptAction(std::vector<std::unique_ptr<script::Assigner>> assigners) : assigners_(std::move(assigners)) {}

  NodeResult tick() override;

 private:
  std::vector<std::unique_ptr<script::Assigner>> assigners_;
};

}  // namespace kodama::builtin

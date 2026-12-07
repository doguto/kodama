#include "builtin/action/script_action.hpp"

namespace kodama::builtin {

Status ScriptAction::on_tick() {
  for (const auto& assignment : assignments_) {
    assignment->execute();
  }
  return Status::Success;
}

}  // namespace kodama::builtin

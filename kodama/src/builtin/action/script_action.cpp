#include "builtin/action/script_action.hpp"

namespace kodama::builtin {

NodeResult ScriptAction::tick() {
  for (const auto& assignment : assignments_) {
    assignment->execute();
  }
  return done(Status::Success);
}

}  // namespace kodama::builtin

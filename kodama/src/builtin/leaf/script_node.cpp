#include "builtin/leaf/script_node.hpp"

namespace kodama::builtin {

NodeResult ScriptNode::tick(Context&) {
  for (const auto& assignment : assignments_) {
    assignment->execute();
  }
  return done(Status::Success);
}

}  // namespace kodama::builtin

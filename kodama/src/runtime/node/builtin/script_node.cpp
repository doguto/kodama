#include "runtime/node/builtin/script_node.hpp"

namespace kodama::runtime {

NodeResult ScriptNode::tick(Context&) {
  for (auto& assignment : assignments_) assignment->execute();
  return done(Status::Success);
}

}  // namespace kodama::runtime

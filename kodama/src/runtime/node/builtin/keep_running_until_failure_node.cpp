#include "runtime/node/builtin/keep_running_until_failure_node.hpp"

namespace kodama::runtime {

NodeResult KeepRunningUntilFailureNode::tick(Context&) { return push_child(child_); }

NodeResult KeepRunningUntilFailureNode::next(const Status child_status) { return child_status == Status::Success ? stay() : done(child_status); }

}  // namespace kodama::runtime

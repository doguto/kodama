#include "runtime/node/builtin/status_map_node.hpp"

namespace kodama::runtime {

NodeResult StatusMapNode::tick(Context&) { return push_child(child_); }

NodeResult StatusMapNode::next(const Status child_status) { return done(child_status == Status::Success ? on_success_ : on_failure_); }

}  // namespace kodama::runtime

#include "runtime/node/builtin/if_node.hpp"

namespace kodama::runtime {

NodeResult IfNode::tick(Context&) { return condition_->evaluate() ? push_child(child_) : done(otherwise_); }

}  // namespace kodama::runtime

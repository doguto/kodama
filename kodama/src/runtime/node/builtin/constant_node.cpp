#include "runtime/node/builtin/constant_node.hpp"

namespace kodama::runtime {

NodeResult ConstantNode::tick(Context&) { return done(status_); }

}  // namespace kodama::runtime

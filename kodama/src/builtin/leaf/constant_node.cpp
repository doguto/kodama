#include "builtin/leaf/constant_node.hpp"

namespace kodama::builtin {

NodeResult ConstantNode::tick(Context&) { return done(status_); }

}  // namespace kodama::builtin

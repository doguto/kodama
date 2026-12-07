#include "builtin/leaf/constant_node.hpp"

namespace kodama::builtin {

NodeResult ConstantNode::tick() { return done(status_); }

}  // namespace kodama::builtin

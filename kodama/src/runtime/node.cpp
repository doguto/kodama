#include "kodama/detail/runtime/node.hpp"

namespace kodama {

NodeResult Node::next(const Status child_status) { return done(child_status); }

}  // namespace kodama

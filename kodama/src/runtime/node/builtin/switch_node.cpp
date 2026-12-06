#include "runtime/node/builtin/switch_node.hpp"

namespace kodama::runtime {

NodeResult SwitchNode::tick(Context&) {
  for (size_t case_index = 0; case_index < cases_.size(); case_index++) {
    if (cases_[case_index]->evaluate()) return push_child(children_[case_index]);
  }
  return push_child(children_.back());
}

}  // namespace kodama::runtime

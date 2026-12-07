#include "builtin/control/switch_node.hpp"

namespace kodama::builtin {

NodeResult SwitchNode::tick(Context&) {
  const size_t case_size = cases_.size();
  for (size_t case_index = 0; case_index < case_size; case_index++) {
    if (cases_[case_index]->evaluate()) return running_child(children_[case_index]);
  }

  // どの case にも当てはまらなければデフォルトの case を返す
  return running_child(children_.back());
}

}  // namespace kodama::builtin

#include "builtin/control/switch_node.hpp"

namespace kodama::builtin {

NodeResult SwitchNode::tick() {
  const size_t case_size = cases_.size();
  for (size_t case_index = 0; case_index < case_size; case_index++) {
    if (cases_[case_index]->evaluate()) return enter_child(case_index);
  }

  // どの case にも当てはまらなければデフォルトの case を返す
  return enter_child(child_count() - 1);
}

}  // namespace kodama::builtin

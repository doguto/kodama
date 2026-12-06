#include "kodama/node/decorator.hpp"

namespace kodama {

Status Child::tick() const {
  if (!strand_.is_running()) strand_.set_root_node(root_);
  return strand_.tick();
}

void Child::halt() const { strand_.halt(); }

bool Child::running() const { return strand_.is_running(); }

}  // namespace kodama

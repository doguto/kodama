#include "kodama/node/decorator.hpp"

namespace kodama {

Status Child::tick() const {
  if (!strand_.is_running()) strand_.start(root_);
  return strand_.tick();
}

void Child::halt() const { strand_.halt(); }

bool Child::running() const { return strand_.is_running(); }

}  // namespace kodama

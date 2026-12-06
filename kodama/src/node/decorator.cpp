#include "kodama/node/decorator.hpp"

namespace kodama {

Status Child::tick() const {
  if (!strand_.is_running()) strand_.start();
  return strand_.tick();
}

}  // namespace kodama

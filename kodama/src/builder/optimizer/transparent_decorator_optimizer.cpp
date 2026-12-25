#include "builder/optimizer/transparent_decorator_optimizer.hpp"

#include "builder/ir/delay.hpp"
#include "builder/ir/repeat.hpp"
#include "builder/ir/retry.hpp"
#include "core/as.hpp"

namespace kodama::builder {

bool TransparentDecoratorOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  if (auto* repeat = as<ir::Repeat>(*node); repeat && repeat->limit == 1) {
    node = std::move(repeat->child);
    return true;
  }

  if (auto* retry = as<ir::Retry>(*node); retry && retry->limit == 1) {
    node = std::move(retry->child);
    return true;
  }

  if (auto* delay = as<ir::Delay>(*node); delay && delay->milliseconds <= 0) {
    node = std::move(delay->child);
    return true;
  }

  return false;
}

}  // namespace kodama::builder

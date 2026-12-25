#include "builder/optimizer/expired_timeout_optimizer.hpp"

#include "builder/ir/constant.hpp"
#include "builder/ir/timeout.hpp"
#include "core/as.hpp"

namespace kodama::builder {

bool ExpiredTimeoutOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* timeout = as<ir::Timeout>(*node);
  if (!timeout || timeout->milliseconds > 0) return false;

  node = std::make_unique<ir::Constant>(timeout->name, timeout->location, Status::Failure);
  return true;
}

}  // namespace kodama::builder

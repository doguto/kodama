#include "builder/optimizer/expired_timeout_optimizer.hpp"

#include "builder/helper/replace_node_helper.hpp"

namespace kodama::builder {

bool ExpiredTimeoutOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* decorator = ir::as<ir::Decorator>(*node);
  if (!decorator || decorator->kind != Kind::Timeout || decorator->parameter > 0) return false;

  node = replace_with_constant_node(Status::Failure, *decorator);
  return true;
}

}  // namespace kodama::builder

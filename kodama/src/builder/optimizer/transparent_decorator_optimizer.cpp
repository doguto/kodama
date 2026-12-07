#include "builder/optimizer/transparent_decorator_optimizer.hpp"

namespace kodama::builder {

bool TransparentDecoratorOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* decorator = ir::as<ir::Decorator>(*node);
  if (!decorator) return false;

  switch (decorator->kind) {
    case Kind::Repeat:
    case Kind::Retry:
      if (decorator->parameter != 1) return false;
      break;
    case Kind::Delay:
      if (decorator->parameter > 0) return false;
      break;
    default:
      return false;
  }

  node = std::move(decorator->child);
  return true;
}

}  // namespace kodama::builder

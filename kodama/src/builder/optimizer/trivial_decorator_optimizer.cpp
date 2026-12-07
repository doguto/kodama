#include "builder/optimizer/trivial_decorator_optimizer.hpp"

#include "builder/optimizer/replace_node_helper.hpp"

namespace kodama::builder {

namespace {

// 子の結果をそのまま返す
bool is_transparent(const ir::Decorator& decorator) {
  switch (decorator.kind) {
    case Kind::Repeat:
    case Kind::Retry: return decorator.parameter == 1;
    case Kind::Delay: return decorator.parameter <= 0;
    default: return false;
  }
}

}  // namespace

bool TrivialDecoratorOptimizer::optimize(std::unique_ptr<ir::Node>& node) const {
  auto* decorator = ir::as<ir::Decorator>(*node);
  if (!decorator) return false;

  if (is_transparent(*decorator)) {
    node = std::move(decorator->child);
    return true;
  }

  if (decorator->kind == Kind::Timeout && decorator->parameter <= 0) {
    node = replace_with_constant_node(Status::Failure, *decorator);
    return true;
  }

  return false;
}

}  // namespace kodama::builder

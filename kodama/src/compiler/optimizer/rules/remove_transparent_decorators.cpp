#include "compiler/optimizer/rules/rule_helper.hpp"
#include "compiler/optimizer/rules/rules.hpp"

namespace kodama::rules {

namespace {

bool is_transparent(const ir::Decorator& decorator) {
  switch (decorator.kind) {
    case Kind::Repeat:
    case Kind::Retry:
      return decorator.parameter == 1;
    case Kind::Delay:
      return decorator.parameter <= 0;
    default:
      return false;
  }
}

}  // namespace

bool RemoveTransparentDecorators::apply(std::unique_ptr<ir::Node>& node) {
  auto* decorator = as<ir::Decorator>(*node);
  if (!decorator || !is_transparent(*decorator)) return false;

  node = std::move(decorator->child);
  return true;
}

}  // namespace kodama::rules

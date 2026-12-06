#include "builder/optimizer/node_optimizer.hpp"

#include "builder/helper/unique_pointer_helper.hpp"
#include "builder/optimizer/node/action_optimizer.hpp"
#include "builder/optimizer/node/control_optimizer.hpp"
#include "builder/optimizer/node/decorator_optimizer.hpp"
#include "builder/optimizer/node/if_else_optimizer.hpp"
#include "builder/optimizer/node/if_optimizer.hpp"
#include "builder/optimizer/node/script_optimizer.hpp"
#include "builder/optimizer/node/switch_optimizer.hpp"

namespace kodama::builder {

std::unique_ptr<ir::Node> NodeOptimizer::optimize(std::unique_ptr<ir::Node> node) const {
  if (ir::as<ir::Action>(*node)) return ActionOptimizer(catalog_).optimize(take<ir::Action>(node));
  if (ir::as<ir::Script>(*node)) return ScriptOptimizer().optimize(take<ir::Script>(node));

  if (const auto* decorator = ir::as<ir::Decorator>(*node)) {
    if (decorator->kind == Kind::If || decorator->kind == Kind::While) return IfOptimizer(catalog_).optimize(take<ir::Decorator>(node));
    return DecoratorOptimizer(catalog_).optimize(take<ir::Decorator>(node));
  }

  const auto* control = ir::as<ir::Control>(*node);
  if (control->kind == Kind::Switch) return SwitchOptimizer(catalog_).optimize(take<ir::Control>(node));
  if (control->kind == Kind::IfElse) return IfElseOptimizer(catalog_).optimize(take<ir::Control>(node));
  return ControlOptimizer(catalog_).optimize(take<ir::Control>(node));
}

}  // namespace kodama::builder

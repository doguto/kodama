#include "compiler/optimizer/node_optimizer.hpp"

#include "compiler/optimizer/node/action_optimizer.hpp"
#include "compiler/optimizer/node/control_optimizer.hpp"
#include "compiler/optimizer/node/decorator_optimizer.hpp"
#include "compiler/optimizer/node/precondition_optimizer.hpp"
#include "compiler/optimizer/node/script_optimizer.hpp"
#include "compiler/optimizer/node/switch_optimizer.hpp"

namespace kodama::optimizer {

namespace {

// 型を確かめたあとで、所有権ごと T として受け取る
template <class T>
std::unique_ptr<T> take(std::unique_ptr<ir::Node>& node) {
  return std::unique_ptr<T>(static_cast<T*>(node.release()));
}

}  // namespace

std::unique_ptr<ir::Node> NodeOptimizer::rebuild(std::unique_ptr<ir::Node> node) const {
  if (ir::as<ir::Action>(*node)) return ActionOptimizer(catalog_).rebuild(take<ir::Action>(node));
  if (ir::as<ir::Script>(*node)) return ScriptOptimizer().rebuild(take<ir::Script>(node));

  if (auto* decorator = ir::as<ir::Decorator>(*node)) {
    if (decorator->kind == Kind::Precondition) return PreconditionOptimizer(catalog_).rebuild(take<ir::Decorator>(node));
    return DecoratorOptimizer(catalog_).rebuild(take<ir::Decorator>(node));
  }

  auto* control = ir::as<ir::Control>(*node);
  if (control->kind == Kind::Switch) return SwitchOptimizer(catalog_).rebuild(take<ir::Control>(node));
  return ControlOptimizer(catalog_).rebuild(take<ir::Control>(node));
}

}  // namespace kodama::optimizer

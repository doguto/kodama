#include "builder/ir/visitor.hpp"

namespace kodama::builder::ir {

void Action::accept(Visitor& visitor) const { visitor.visit(*this); }
void Script::accept(Visitor& visitor) const { visitor.visit(*this); }
void Constant::accept(Visitor& visitor) const { visitor.visit(*this); }
void Decorator::accept(Visitor& visitor) const { visitor.visit(*this); }
void Repeat::accept(Visitor& visitor) const { visitor.visit(*this); }
void Retry::accept(Visitor& visitor) const { visitor.visit(*this); }
void Timeout::accept(Visitor& visitor) const { visitor.visit(*this); }
void Delay::accept(Visitor& visitor) const { visitor.visit(*this); }
void If::accept(Visitor& visitor) const { visitor.visit(*this); }
void While::accept(Visitor& visitor) const { visitor.visit(*this); }
void CustomDecorator::accept(Visitor& visitor) const { visitor.visit(*this); }
void Control::accept(Visitor& visitor) const { visitor.visit(*this); }
void Parallel::accept(Visitor& visitor) const { visitor.visit(*this); }
void ParallelAll::accept(Visitor& visitor) const { visitor.visit(*this); }
void IfElse::accept(Visitor& visitor) const { visitor.visit(*this); }
void Switch::accept(Visitor& visitor) const { visitor.visit(*this); }
void CustomControl::accept(Visitor& visitor) const { visitor.visit(*this); }

}  // namespace kodama::builder::ir

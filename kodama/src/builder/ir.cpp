#include "builder/ir.hpp"

namespace kodama::builder::ir {

void Action::accept(Visitor& visitor) { visitor.visit(*this); }
void Script::accept(Visitor& visitor) { visitor.visit(*this); }
void Constant::accept(Visitor& visitor) { visitor.visit(*this); }
void Decorator::accept(Visitor& visitor) { visitor.visit(*this); }
void Control::accept(Visitor& visitor) { visitor.visit(*this); }

}  // namespace kodama::builder::ir

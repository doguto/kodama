#include "kodama/node/component.hpp"

namespace kodama {

void Component::declare_port(PortDeclaration declaration) { ports_.push_back(std::move(declaration)); }

}  // namespace kodama

#include "kodama/node/port_owner.hpp"

namespace kodama {

void PortOwner::declare_port(PortDeclaration declaration) { ports_.push_back(std::move(declaration)); }

}  // namespace kodama

#include "kodama/component/component.hpp"

#include "component/port_declaration_scope.hpp"

namespace kodama {

namespace {

// hpp に置くと共有ライブラリごとに別の実体ができうるので、この cpp に閉じる
thread_local PortDeclarationScope* current_scope = nullptr;

}  // namespace

PortDeclarationScope::PortDeclarationScope(std::vector<PortDeclaration>& declarations)
    : declarations_(declarations), previous_(current_scope) {
  current_scope = this;
}

PortDeclarationScope::~PortDeclarationScope() { current_scope = previous_; }

Component::Component() {
  if (current_scope != nullptr && current_scope->owner_ == nullptr) current_scope->owner_ = this;
}

void Component::declare_port(PortDeclaration declaration) {
  if (current_scope == nullptr || current_scope->owner_ != this) return;
  current_scope->declarations_.push_back(std::move(declaration));
}

}  // namespace kodama

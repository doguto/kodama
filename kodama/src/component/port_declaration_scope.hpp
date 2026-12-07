#pragma once
#include <vector>

#include "kodama/component/component.hpp"

namespace kodama {

// この間に作られた Component のポートの宣言を declarations に集める。builder が Component を作る間だけ立てる。
// 集めるのは、この間に最初に作られた Component（基底はメンバより先に作られるので、作ろうとしているもの自身）の宣言だけで、
// コンストラクタの中で別の Component を作っても混ざらない
class PortDeclarationScope {
 public:
  explicit PortDeclarationScope(std::vector<PortDeclaration>& declarations);
  ~PortDeclarationScope();

  PortDeclarationScope(const PortDeclarationScope&) = delete;
  PortDeclarationScope& operator=(const PortDeclarationScope&) = delete;

 private:
  friend class Component;

  std::vector<PortDeclaration>& declarations_;
  const Component* owner_ = nullptr;
  PortDeclarationScope* previous_;
};

}  // namespace kodama

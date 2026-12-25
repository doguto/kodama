#pragma once
#include <cstdint>

#include "kodama/runtime/node.hpp"

namespace kodama {

namespace builder {
class NodeGenerator;
}

// 子を1つ持つノード。TreeBuilder::register_node<T>("Name") で登録し、XML では子を1つ書く。
// 子は親と同じ strand に積まれるので、Decorator 自身は Action に数えない。
// tick() は入るときに呼ばれ、enter_child() で子に入るか、done() で終わるか、stay() で先端に留まる（次の tick にまた tick() される）。
// 子が終わると next() が呼ばれる。子が Running の間も見張るなら、コンストラクタで enable_check() して check() を書く
class Decorator : public Node {
 protected:
  NodeResult enter_child() const { return running_child(child_); }

 private:
  friend class builder::NodeGenerator;

  uint32_t child_ = 0;
};

}  // namespace kodama

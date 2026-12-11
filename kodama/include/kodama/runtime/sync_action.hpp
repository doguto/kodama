#pragma once
#include <cassert>

#include "kodama/core/status.hpp"
#include "kodama/component/context.hpp"
#include "kodama/runtime/node.hpp"

namespace kodama {

// すぐ終わる葉。TreeBuilder::register_node<T>("Name") で登録し、XML では子を書かない。
// tick() は入るたびに1回呼ばれ、done(Status::Success) か done(Status::Failure) で終わる。Running にはならない.
// Running にならないので Action の枠を使わず、1 tick に何個でも続けて tick() される。
// 何 tick もかかる処理や、止めるときの後始末（on_halt）が要る処理は Action で書く
class SyncAction : public Node {
 protected:
  SyncAction() = default;

  // Success / Failure だけを返す。Running は返せない
  static constexpr NodeResult done(const Status status) {
    assert(status != Status::Running && "SyncAction cannot return Running");
    return Node::done(status);
  }

 private:
  // 先端に留まれない
  using Node::stay;
};

}  // namespace kodama

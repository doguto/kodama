#pragma once
#include "kodama/core/status.hpp"
#include "kodama/component/context.hpp"
#include "kodama/runtime/node.hpp"

namespace kodama {

// XML に要素として書く葉。TreeBuilder::register_node<T>("Name") で登録する。
// 1 tick に on_tick() されるのは1つの Action だけ
class Action : public Node {
 public:
  Action() : Node(detail::UsesActionSlot{}) {}

  // Running でない状態から入ったとき、on_tick の前に1回呼ばれる
  virtual void on_start() {}

  virtual Status on_tick() = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void on_halt() {}

 protected:
  explicit Action(detail::InstantAction) {}

 private:
  NodeResult tick() final;
  void halt() final;

  bool running_ = false;
};

}  // namespace kodama

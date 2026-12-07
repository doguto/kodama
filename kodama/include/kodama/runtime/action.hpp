#pragma once
#include "kodama/core/status.hpp"
#include "kodama/component/context.hpp"
#include "kodama/detail/runtime/node.hpp"

namespace kodama {

// XML に要素として書く葉。TreeBuilder::register_node<T>("Name") で登録する。
// 1 tick に on_tick() されるのは1つの Action だけ
class Action : public Node {
 public:
  Action() { used_action = true; }

  // Running でない状態から入ったとき、on_tick の前に1回呼ばれる
  virtual void on_start(Context&) {}

  virtual Status on_tick(Context& context) = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void on_halt() {}

 private:
  NodeResult tick(Context& context) final;
  void halt() final;

  bool running_ = false;
};

}  // namespace kodama

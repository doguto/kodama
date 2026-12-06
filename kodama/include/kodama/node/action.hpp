#pragma once
#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/port_owner.hpp"

namespace kodama {

// XML に要素として書く葉。TreeBuilder::register_node<T>("Name") で登録する。
// 1 tick に tick() されるのは1つの Action だけ
class Action : public PortOwner {
 public:
  // Running でない状態から入ったとき、tick の前に1回呼ばれる
  virtual void start(Context&) {}

  virtual Status tick(Context& context) = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void halt() {}
};

}  // namespace kodama

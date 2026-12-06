#pragma once
#include "kodama/core/status.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/port_owner.hpp"

namespace kodama {

// 独自デコレータに渡す子の操作。子は自分の strand で実行されるので、深い子でも安い。
class Child {
 public:
  explicit Child(Strand& strand) : strand_(strand) {}

  // Running 中なら続きから、そうでなければ最初から
  Status tick() const;

  // 実行中なら止める。次の tick() は最初から
  void halt() const { strand_.halt(); }

  bool running() const { return strand_.is_running(); }

 private:
  Strand& strand_;
};

// 子を1つ持つ独自ノード。TreeBuilder::register_node<T>("Name") で登録し、XML では子を1つ書く。
// 入ったときは start(Context&) のあとに tick が呼ばれ、以降は毎 tick 呼ばれる（子が Running の間も）。
// Running 以外を返したときに子が実行中なら、自動で halt される。
class Decorator : public PortOwner {
 public:
  virtual void start(Context&) {}

  virtual Status tick(Context& context, Child& child) = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void halt() {}
};

}  // namespace kodama

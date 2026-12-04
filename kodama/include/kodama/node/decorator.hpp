#pragma once
#include <cstdint>

#include "kodama/node/leaf.hpp"

namespace kodama {

// 独自デコレータに渡す子の操作。子の tick は実行中パスの記録・再開に乗るので、深い子でも安い。
class Child {
 public:
  struct Operations {
    virtual Status child_tick(uint32_t node) = 0;
    virtual void child_halt(uint32_t node) = 0;
    virtual bool child_running(uint32_t node) const = 0;

   protected:
    ~Operations() = default;
  };

  Child(Operations* operations, uint32_t node) : operations_(operations), node_(node) {}

  // Running 中なら続きから、そうでなければ最初から
  Status tick() { return operations_->child_tick(node_); }

  // 実行中なら止める。次の tick() は最初から
  void halt() { operations_->child_halt(node_); }

  bool running() const { return operations_->child_running(node_); }

 private:
  Operations* operations_;
  uint32_t node_;
};

// 子を1つ持つ独自ノード。葉と同じく TreeBuilder::register_node<T>("Name") で登録し、XML では子を1つ書く。
// 入ったときは start(Context&) のあとに tick が呼ばれ、以降は毎 tick 呼ばれる（子が Running の間も）。
// Running 以外を返したときに子が実行中なら、自動で halt される。
class Decorator : public Leaf {
 public:
  virtual Status tick(Context& context, Child& child) = 0;

  // Leaf としての tick は Executor から呼ばれない
  Status tick(Context&) final { return Status::Failure; }
};

}  // namespace kodama

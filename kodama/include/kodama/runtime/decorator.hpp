#pragma once
#include <cstdint>
#include <optional>

#include "kodama/core/status.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/component/context.hpp"
#include "kodama/detail/runtime/node.hpp"

namespace kodama {

namespace builder {
class Generator;
}

// Decorator に渡す子の操作。子は自分の strand で実行されるので、深い子でも安い。
class Child {
 public:
  Child(Strand& strand, uint32_t root) : strand_(strand), root_(root) {}

  // Running 中なら続きから、そうでなければ最初から
  Status tick() const;

  // 実行中なら止める。次の tick() は最初から
  void halt() const;

  bool running() const;

 private:
  Strand& strand_;
  uint32_t root_;
};

// 子を1つ持つ独自ノード。TreeBuilder::register_node<T>("Name") で登録し、XML では子を1つ書く。
// 入ったときは on_start(Context&) のあとに on_tick が呼ばれ、以降は毎 tick 呼ばれる（子が Running の間も）。
// Running 以外を返したときに子が実行中なら、自動で halt される。
class Decorator : public Node {
 public:
  Decorator() { used_action = true; }

  virtual void on_start(Context&) {}

  virtual Status on_tick(Context& context, Child& child) = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void on_halt() {}

 private:
  friend class builder::Generator;

  // strand は Tree が要るので、catalog が作ったあとで Generator が渡す
  void attach(Tree& tree, uint32_t child);

  NodeResult tick(Context& context) final;
  void halt() final;

  std::optional<Strand> strand_;
  uint32_t child_ = 0;
  bool running_ = false;
};

}  // namespace kodama

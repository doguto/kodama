#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <memory_resource>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/component/context.hpp"
#include "kodama/detail/runtime/inbox.hpp"
#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/detail/runtime/waker.hpp"
#include "kodama/detail/tree/definition.hpp"

namespace kodama {

namespace builder {
class Generator;
}

// 実行するツリー。TreeBuilder::build で作る。tick() は tick スレッドから、post() / wake() は他スレッドから呼ぶ。
class Tree {
 public:
  ~Tree() = default;
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;

  // Strand に root の index を積む
  void initialize();

  // hpp: 毎 tick 呼ばれる
  Status tick() {
    inbox_.drain(*blackboard_);
    context_.reset_tick_context();
    return main_.tick();
  }

  void halt();

  // 起こされたら true
  bool sleep(std::chrono::microseconds duration);

  // --- 任意のスレッド

  void wake();

  // 次の tick の開始時に適用される。T はスロットの型と一致させるため、推論させずに明示する
  template <typename T>
  void post(std::string key, std::type_identity_t<T> value) {
    inbox_.post<T>(std::move(key), std::move(value));
  }

  // --- 状態確認

  Blackboard& blackboard() const { return *blackboard_; }
  const TreeDefinition& definition() const { return *definition_; }
  size_t size() const;
  const std::vector<uint32_t>& running_path() const;

  // Delay・Timeout・葉の ctx.now() がこの時計を使う
  void set_clock(Context::ClockFunction function, void* argument);

 private:
  friend class builder::Generator;
  friend class Strand;

  Tree(std::shared_ptr<const TreeDefinition> definition, std::shared_ptr<Blackboard> blackboard);

  // 宣言順 = 構築順なので並べ替えないこと
  std::shared_ptr<const TreeDefinition> definition_;
  std::shared_ptr<Blackboard> blackboard_;
  Context context_;

  // ノード（組み込み・Action・Decorator）と、式の中の Condition を前順に並べて置く。
  // tick で上り下りするノードがメモリ上でも近くなり、ヒープの散らかり具合に左右されない
  std::pmr::monotonic_buffer_resource node_memory_;

  // 種類ごとのノード。Parallel などがこの Tree を参照するため、Generator が構築のあとで入れる。
  // node_memory_ より後に宣言して、領域より先に破棄する
  std::vector<NodePointer> nodes_;

  Strand main_;
  Inbox inbox_;
  Waker waker_;
};

}  // namespace kodama

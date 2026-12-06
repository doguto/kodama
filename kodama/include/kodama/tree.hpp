#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/context.hpp"
#include "kodama/detail/runtime/inbox.hpp"
#include "kodama/detail/runtime/node.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/detail/runtime/waker.hpp"
#include "kodama/trace/tracer.hpp"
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
  const std::vector<std::string>& names() const { return definition_->names; }
  Status status(const uint32_t index) const { return status_[index]; }
  const std::vector<uint32_t>& running_path() const;
  void set_tracer(Tracer* tracer) { tracer_ = tracer; }

  // Delay・Timeout・葉の ctx.now() がこの時計を使う
  void set_clock(Context::ClockFunction function, void* argument);

 private:
  friend class builder::Generator;
  friend class Strand;

  Tree(std::shared_ptr<const TreeDefinition> definition, std::shared_ptr<Blackboard> blackboard);

  void set_status(uint32_t index, Status status);

  // 宣言順 = 構築順なので並べ替えないこと
  std::shared_ptr<const TreeDefinition> definition_;
  std::shared_ptr<Blackboard> blackboard_;
  Context context_;

  // 種類ごとのノード。Parallel などがこの Tree を参照するため、Generator が構築のあとで入れる
  std::vector<std::unique_ptr<runtime::Node>> nodes_;

  // 直近の結果（トレース・状態確認用）。実行の判断には使わない
  std::vector<Status> status_;
  Tracer* tracer_ = nullptr;

  Strand main_;
  Inbox inbox_;
  Waker waker_;
};

}  // namespace kodama

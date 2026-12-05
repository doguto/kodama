#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/detail/runtime/executor.hpp"
#include "kodama/detail/runtime/inbox.hpp"
#include "kodama/detail/runtime/invalidation.hpp"
#include "kodama/detail/runtime/waker.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/detail/tree/definition.hpp"

namespace kodama {

namespace builder {
class Generator;
}

// 実行するツリー。TreeBuilder::build で作る。tick() は tick スレッドから、post() / wake() は
// 他スレッドから呼ぶ。
class Tree {
 public:
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;

  // --- tick スレッド

  Status tick() {
    inbox_.drain(*blackboard_);
    context_.new_tick();
    return executor_->tick();
  }

  void halt() { executor_->halt(); }

  // 起こされたら true
  bool sleep(std::chrono::microseconds duration) { return waker_.sleep(duration); }

  // --- 任意のスレッド

  void wake() { waker_.wake(); }

  // 次の tick の開始時に適用される
  void post(Inbox::Function function) { inbox_.post(std::move(function)); }

  // --- 状態確認

  Blackboard& blackboard() { return *blackboard_; }
  const TreeDefinition& definition() const { return *definition_; }
  size_t size() const { return definition_->size(); }
  const std::vector<std::string>& names() const { return definition_->names; }
  Status status(uint32_t index) const { return executor_->state().status[index]; }
  const std::vector<uint32_t>& running_path() const { return executor_->running_path(); }
  void set_tracer(Tracer* tracer) { executor_->set_tracer(tracer); }

  // Delay・Timeout・葉の ctx.now() がこの時計を使う
  void set_clock(Context::ClockFunction function, void* argument) { context_.set_clock(function, argument); }

 private:
  friend class builder::Generator;

  Tree(std::shared_ptr<const TreeDefinition> definition, std::vector<std::unique_ptr<Leaf>> leaves, std::shared_ptr<Blackboard> blackboard);

  // 宣言順 = 構築順なので並べ替えないこと
  std::shared_ptr<const TreeDefinition> definition_;
  std::shared_ptr<Blackboard> blackboard_;
  std::vector<std::unique_ptr<Leaf>> leaves_;
  Invalidation invalidation_;
  Context context_;
  std::unique_ptr<Executor> executor_;
  Inbox inbox_;
  Waker waker_;
};

}  // namespace kodama

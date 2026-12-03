#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/context.hpp"
#include "kodama/node/leaf.hpp"
#include "kodama/node/registry.hpp"
#include "kodama/runtime/executor.hpp"
#include "kodama/runtime/inbox.hpp"
#include "kodama/runtime/invalidation.hpp"
#include "kodama/runtime/waker.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/tree/definition.hpp"

namespace kodama {

// TreeDefinition の実行インスタンス。リーフを生成（ポートをブラックボードに対して解決）し、
// ランタイムの各部品を結び付ける。tick() は tick スレッドから、post() / wake() は
// 他スレッドから呼ぶ。
class Tree {
 public:
  Tree(
      std::shared_ptr<const TreeDefinition> definition,
      const Registry& registry,
      std::shared_ptr<Blackboard> blackboard = std::make_shared<Blackboard>());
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

#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "kodama/blackboard/blackboard.hpp"
#include "kodama/node/context.hpp"
#include "kodama/detail/runtime/inbox.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/detail/runtime/waker.hpp"
#include "kodama/trace/tracer.hpp"
#include "kodama/detail/tree/definition.hpp"

namespace kodama {

namespace builder {
class Generator;
}

namespace runtime {
class Node;
}

// 実行するツリー。TreeBuilder::build で作る。tick() は tick スレッドから、post() / wake() は他スレッドから呼ぶ。
class Tree {
 public:
  ~Tree();
  Tree(const Tree&) = delete;
  Tree& operator=(const Tree&) = delete;

  // root を積み直す。build 時に一度呼ばれるので、終了後や halt() 後にもう一度実行するときに呼ぶ
  void initialize() { main_.start(); }

  // hpp: 毎 tick 呼ばれる
  Status tick() {
    inbox_.drain(*blackboard_);
    context_.reset_tick_context();
    return main_.tick();
  }

  void halt() { main_.halt(); }

  // 起こされたら true
  bool sleep(const std::chrono::microseconds duration) { return waker_.sleep(duration); }

  // --- 任意のスレッド

  void wake() { waker_.wake(); }

  // 次の tick の開始時に適用される
  void post(Inbox::Function function) { inbox_.post(std::move(function)); }

  // --- 状態確認

  Blackboard& blackboard() const { return *blackboard_; }
  const TreeDefinition& definition() const { return *definition_; }
  size_t size() const { return definition_->size(); }
  const std::vector<std::string>& names() const { return definition_->names; }
  Status status(const uint32_t index) const { return status_[index]; }
  const std::vector<uint32_t>& running_path() const { return main_.path(); }
  void set_tracer(Tracer* tracer) { tracer_ = tracer; }

  // Delay・Timeout・葉の ctx.now() がこの時計を使う
  void set_clock(const Context::ClockFunction function, void* argument) { context_.set_clock(function, argument); }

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

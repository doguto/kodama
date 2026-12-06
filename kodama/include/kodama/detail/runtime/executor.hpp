#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "kodama/node/context.hpp"
#include "kodama/node/decorator.hpp"
#include "kodama/detail/runtime/strand.hpp"
#include "kodama/detail/tree/definition.hpp"
#include "kodama/trace/tracer.hpp"

namespace kodama {

namespace runtime {
class Node;
}

// 実行中のノードを strand（stack）に積み、次の tick はその先端から再開する。
//   1. strand の下から、need_check なノードを tick() して検査する
//   2. 検査が通れば先端を tick() する
//   3. 子を返されたら積んで tick() し、終わったら pop して親の next() に結果を渡す。Running が出るまで繰り返す
// Action は 1 strand・1 tick に1つだけ tick() する。2つめは積むだけにして、次の tick に回す。
// Parallel・独自デコレータは、子ごとに別の strand を持つ
class Executor : private Child::Operations {
 public:
  Executor(const TreeDefinition& definition, Context& context);
  ~Executor();
  Executor(const Executor&) = delete;
  Executor& operator=(const Executor&) = delete;

  // 種類ごとのノードは Generator が作る。Parallel などがこの Executor を参照するため、構築のあとで渡す
  void set_nodes(std::vector<std::unique_ptr<runtime::Node>> nodes);

  Status tick() { return run(strands_[0], 0); }
  void halt() { truncate(strands_[0], 0); }

  // strand を 1 tick 進める。空なら root から始める
  Status run(Strand& strand, uint32_t root);

  // 位置 length より上を、先端から halt して外す
  void truncate(Strand& strand, size_t length);

  Strand& child_strand(uint32_t node, uint32_t child_index) { return strands_[definition_.child_strands[node] + child_index]; }
  Child::Operations* child_operations() { return this; }

  void set_tracer(Tracer* tracer) { tracer_ = tracer; }
  Status status(uint32_t index) const { return status_[index]; }
  const std::vector<uint32_t>& running_path() const { return strands_[0].path; }

 private:
  void set(uint32_t index, Status status) {
    if (tracer_ && status_[index] != status) tracer_->on_status(index, status_[index], status, context_);
    status_[index] = status;
  }

  void pop(Strand& strand, Status status);

  Status child_tick(uint32_t node) override;
  void child_halt(uint32_t node) override;
  bool child_running(uint32_t node) const override { return !strands_[definition_.child_strands[node]].path.empty(); }

  const TreeDefinition& definition_;
  Context& context_;
  std::vector<std::unique_ptr<runtime::Node>> nodes_;
  std::vector<Strand> strands_;

  // 直近の結果（トレース・状態確認用）
  std::vector<Status> status_;

  Tracer* tracer_ = nullptr;
};

}  // namespace kodama

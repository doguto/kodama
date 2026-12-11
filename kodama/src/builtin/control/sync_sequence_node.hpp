#pragma once
#include <cstdint>
#include <vector>

#include "kodama/runtime/sync_action.hpp"

namespace kodama::builtin {

// 最適化でまとめた、すぐ終わる子だけの Sequence（stop = Failure）・Fallback（stop = Success）。
// 子を strand に積まず、その場で順に tick する
class SyncSequenceNode final : public SyncAction {
 public:
  explicit SyncSequenceNode(const Status stop) : stop_(stop) {}

  // 子は自分より後に作られるので、Generator が全部作ってから渡す
  void set_children(std::vector<Node*> children) { children_ = std::move(children); }

  NodeResult tick() override;

  // 子が例外を投げたあとに割り込まれたときだけ呼ばれる。積んでいたときと同じく、投げた子から止める
  void halt() override;

 private:
  std::vector<Node*> children_;
  Status stop_;

  // 子が例外を投げたら、次の tick はその子から再開する。積んでいたときと同じ
  uint32_t resume_ = 0;
};

}  // namespace kodama::builtin

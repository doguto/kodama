#pragma once
#include <cstdint>
#include <memory>

#include "kodama/core/status.hpp"
#include "kodama/component/component.hpp"
#include "kodama/detail/runtime/action_slot.hpp"

namespace kodama {

class Strand;

namespace builder {
class NodeGenerator;
}

class Decorator;
class Control;

// next_child があれば、その子を積む。無ければ status が Running ならこの tick を終え、
// Success / Failure なら自分が終わった
struct NodeResult {
  static constexpr uint32_t no_child = UINT32_MAX;

  Status status;
  uint32_t next_child = no_child;
};

// strand に積まれて実行されるもの。Action・Decorator・Control の基底で、ユーザーは直接継承しない
class Node : public Component {
 public:
  // 積んだ直後と、子を積まずに Running を返したあと先端として再開するときに呼ばれる
  virtual NodeResult tick() = 0;

  // 積んだ子が終わったときに呼ばれる
  virtual NodeResult next(Status child_status);

  // 終わる前に strand から外されるときに呼ばれる。入る前の状態に戻す
  virtual void halt() {}

  // enable_check() したノードだけ、strand に載っている間、毎 tick 先端より先に呼ばれる。
  // Running なら通過。Success / Failure なら上を halt して外し、その Status で終わる
  virtual Status check() { return Status::Running; }

 protected:
  Node() = default;
  explicit Node(detail::UsesActionSlot) : used_action_(true) {}

  // check() を使うノードは、tick() と next() で子を積むか終わるかし、子を積まずに Running で留まらない。
  // そのため tick() は入るときに1回だけ呼ばれる
  void enable_check() { need_check_ = true; }

  static constexpr NodeResult done(const Status status) { return {status, NodeResult::no_child}; }
  static constexpr NodeResult stay() { return {Status::Running, NodeResult::no_child}; }

 private:
  friend class Strand;
  friend class builder::NodeGenerator;
  friend class Decorator;
  friend class Control;

  // 子は Decorator・Control の enter_child() で積む
  static constexpr NodeResult running_child(const uint32_t child) { return {Status::Running, child}; }

  bool need_check_ = false;

  // tick() するとこの tick の Action の枠を使う
  bool used_action_ = false;

  // Tree の中の添字。Strand は Node* を積むので、running_path() で添字に戻すのに使う。NodeGenerator が設定する
  uint32_t index_ = 0;
};

using NodePointer = std::unique_ptr<Node, ComponentDestroyer>;

}  // namespace kodama

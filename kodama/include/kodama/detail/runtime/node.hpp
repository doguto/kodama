#pragma once
#include <cstdint>
#include <memory>

#include "kodama/core/status.hpp"
#include "kodama/component/component.hpp"
#include "kodama/component/context.hpp"

namespace kodama {

// next_child があれば、その子を積む。無ければ status が Running ならこの tick を終え、
// Success / Failure なら自分が終わった
struct NodeResult {
  static constexpr uint32_t no_child = UINT32_MAX;

  Status status;
  uint32_t next_child = no_child;
};

// strand に積まれて実行されるもの。Action・Decorator・組み込みの制御ノードの基底
class Node : public Component {
 public:
  // 積んだ直後と、先端として再開するときに呼ばれる。need_check なら strand に載っている間、毎 tick の検査でも呼ばれ、
  // そのときは stay() が「通過」
  virtual NodeResult tick(Context& context) = 0;

  // 積んだ子が終わったときに呼ばれる
  virtual NodeResult next(Status child_status);

  // 終わる前に strand から外されるときに呼ばれる。入る前の状態に戻す
  virtual void halt() {}

  bool need_check = false;

  // tick() するとこの tick の Action の枠を使う（Action・Parallel・Decorator）
  bool used_action = false;

 protected:
  static constexpr NodeResult running_child(const uint32_t child) { return {Status::Running, child}; }
  static constexpr NodeResult done(const Status status) { return {status, NodeResult::no_child}; }
  static constexpr NodeResult stay() { return {Status::Running, NodeResult::no_child}; }
};

using NodePointer = std::unique_ptr<Node, ComponentDestroyer>;

}  // namespace kodama

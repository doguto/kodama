#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"

namespace kodama::runtime {

inline constexpr uint32_t no_child = UINT32_MAX;

// next_child があれば、その子を積む。無ければ status が Running ならこの tick を終え、
// Success / Failure なら自分が終わった
struct NodeResult {
  Status status;
  uint32_t next_child = no_child;
};

inline NodeResult push_child(uint32_t child) { return {Status::Running, child}; }
inline NodeResult done(Status status) { return {status, no_child}; }
inline NodeResult stay() { return {Status::Running, no_child}; }

class Node {
 public:
  virtual ~Node() = default;

  // 積んだ直後と、先端として再開するときに呼ばれる。need_check なら strand に載っている間、毎 tick の検査でも呼ばれ、
  // そのときは stay() が「通過」
  virtual NodeResult tick(Context& context) = 0;

  // 積んだ子が終わったときに呼ばれる
  virtual NodeResult next(Status child_status) { return done(child_status); }

  // 終わる前に strand から外されるときに呼ばれる。入る前の状態に戻す
  virtual void halt() {}

  bool need_check = false;

  // tick() するとこの tick の Action の枠を使う（Action・Parallel・独自デコレータ）
  bool uses_action = false;
};

}  // namespace kodama::runtime

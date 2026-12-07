#pragma once
#include "kodama/core/status.hpp"
#include "kodama/component/context.hpp"
#include "kodama/detail/runtime/node.hpp"

namespace kodama {

// strand に載っている間、毎 tick 先端より先に check() されるノード。
// tick() と next() は子を積むか終わるかで、子を積まずに Running で留まらない。そのため tick() は入るときに1回だけ呼ばれる
class CheckpointNode : public Node {
 public:
  // Running なら通過。Success / Failure なら上を halt して外し、その Status で終わる
  virtual Status check(Context& context) = 0;

 protected:
  CheckpointNode() { need_check = true; }
};

}  // namespace kodama

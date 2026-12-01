#pragma once
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"

namespace kodama {

// Base class of user nodes.
class Leaf {
 public:
  virtual ~Leaf() = default;
  virtual Status tick(Ctx& ctx) = 0;  // may return Running
  virtual void halt() {}

  // pure == result depends only on input ports (no side effects, no hidden
  // state). Pure leaves are memoized on their input versions.
  bool pure = false;
  std::vector<SlotBase*> deps;  // input slots, filled by Binder
};

}  // namespace kodama

#pragma once
#include <cstdint>

#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"

namespace kodama {

// ノードのステータスが変化したときに通知される。
class Tracer {
 public:
  virtual ~Tracer() = default;
  virtual void on_status(uint32_t node, Status prev, Status now, const Ctx& ctx) = 0;
};

}  // namespace kodama

#include "kodama/node/builtin.hpp"

#include <chrono>

namespace kodama {

namespace {
template <Status S>
struct Always final : Leaf {
  explicit Always(Binder& b) { b.set_pure(); }
  Status tick(Ctx&) override { return S; }
};

struct Sleep final : Leaf {
  In<int> msec;
  Clock::time_point until{};
  bool waiting = false;
  explicit Sleep(Binder& b) : msec(b.in<int>("msec")) {}
  Status tick(Ctx& ctx) override {
    if (!waiting) {
      until = ctx.now() + std::chrono::milliseconds(*msec);
      waiting = true;
    }
    if (ctx.now() < until) return Status::Running;
    waiting = false;
    return Status::Success;
  }
  void halt() override { waiting = false; }
};
}  // namespace

const Registry& builtin_registry() {
  static const Registry r = [] {
    Registry r;
    r.add<Always<Status::Success>>("AlwaysSuccess");
    r.add<Always<Status::Failure>>("AlwaysFailure");
    r.add<Sleep>("Sleep");
    r.add<Sleep>("Wait");
    return r;
  }();
  return r;
}

}  // namespace kodama

#include "kodama/node/builtin.hpp"

#include <chrono>

namespace kodama {

namespace {
template <Status S>
struct Always final : Leaf {
  explicit Always(Binder& binder) { binder.set_pure(); }
  Status tick(Context&) override { return S; }
};

struct Sleep final : Leaf {
  In<int> milliseconds;
  Clock::time_point until{};
  bool waiting = false;
  explicit Sleep(Binder& binder) : milliseconds(binder.in<int>(binder.has("msec") ? "msec" : "milliseconds")) {}
  Status tick(Context& context) override {
    if (!waiting) {
      until = context.now() + std::chrono::milliseconds(*milliseconds);
      waiting = true;
    }
    if (context.now() < until) return Status::Running;
    waiting = false;
    return Status::Success;
  }
  void halt() override { waiting = false; }
};
}  // namespace

const Registry& builtin_registry() {
  static const Registry registry = [] {
    Registry registry;
    registry.add<Always<Status::Success>>("AlwaysSuccess");
    registry.add<Always<Status::Failure>>("AlwaysFailure");
    registry.add<Sleep>("Sleep");
    registry.add<Sleep>("Wait");
    return registry;
  }();
  return registry;
}

}  // namespace kodama

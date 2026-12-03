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

  explicit Sleep(Binder& binder) : milliseconds(binder.in<int>(binder.has("msec") ? "msec" : "milliseconds")) {}

  void start(Context& context) override { until = context.now() + std::chrono::milliseconds(*milliseconds); }

  Status tick(Context& context) override { return context.now() < until ? Status::Running : Status::Success; }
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

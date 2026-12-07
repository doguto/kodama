#include "node/builtin.hpp"

#include <chrono>

#include "kodama/component/port.hpp"
#include "kodama/runtime/action.hpp"

namespace kodama {

namespace {

template <Status S>
struct Always final : Action {
  Status on_tick(Context&) override { return S; }
};

struct Sleep final : Action {
  In<int> milliseconds{this, "milliseconds"};
  Clock::time_point until{};

  void on_start(Context& context) override { until = context.now() + std::chrono::milliseconds(*milliseconds); }

  Status on_tick(Context& context) override { return context.now() < until ? Status::Running : Status::Success; }
};

}  // namespace

void add_builtin_nodes(NodeCatalog& catalog) {
  catalog.add<Always<Status::Success>>("AlwaysSuccess", NodeCategory::Action);
  catalog.add<Always<Status::Failure>>("AlwaysFailure", NodeCategory::Action);
  catalog.mark_constant("AlwaysSuccess", Status::Success);
  catalog.mark_constant("AlwaysFailure", Status::Failure);
  catalog.add<Sleep>("Sleep", NodeCategory::Action);
  catalog.add<Sleep>("Wait", NodeCategory::Action);
}

}  // namespace kodama

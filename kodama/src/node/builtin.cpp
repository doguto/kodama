#include "node/builtin.hpp"

#include <chrono>

#include "kodama/blackboard/port.hpp"

namespace kodama {

namespace {

template <Status S>
struct Always final : Leaf {
  Always() { pure = true; }

  Status tick(Context&) override { return S; }
};

struct Sleep final : Leaf {
  In<int> milliseconds{this, "milliseconds"};
  Clock::time_point until{};

  void start(Context& context) override { until = context.now() + std::chrono::milliseconds(*milliseconds); }

  Status tick(Context& context) override { return context.now() < until ? Status::Running : Status::Success; }
};

}  // namespace

void add_builtin_nodes(NodeCatalog& catalog) {
  catalog.add<Always<Status::Success>>("AlwaysSuccess");
  catalog.add<Always<Status::Failure>>("AlwaysFailure");
  catalog.mark_constant("AlwaysSuccess", Status::Success);
  catalog.mark_constant("AlwaysFailure", Status::Failure);
  catalog.add<Sleep>("Sleep");
  catalog.add<Sleep>("Wait");
}

}  // namespace kodama

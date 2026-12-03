#include "engines/kodama/nodes.hpp"

#include <kodama/blackboard/port.hpp>
#include <kodama/core/status.hpp>
#include <kodama/node/binder.hpp>
#include <kodama/node/context.hpp>
#include <kodama/node/leaf.hpp>
#include <kodama/node/registry.hpp>

#include <cstdint>
#include <memory>

#include "common/alloc_counter.hpp"

namespace kodama_engine {
namespace {

using kodama::Binder;
using kodama::Context;
using kodama::Status;

struct Noop : kodama::Leaf {
  Noop(Binder&) {}
  Status tick(Context&) override {
    global_sink = global_sink + 1;
    return Status::Success;
  }
};

struct Running : kodama::Leaf {
  Running(Binder&) {}
  Status tick(Context&) override { return Status::Running; }
};

struct IsPositive : kodama::Leaf {
  kodama::In<int64_t> value;
  IsPositive(Binder& binder, bool pure) : value(binder.in<int64_t>("x")) { binder.set_pure(pure); }
  Status tick(Context&) override { return *value > 0 ? Status::Success : Status::Failure; }
};

struct ReadInteger : kodama::Leaf {
  kodama::In<int64_t> in;
  ReadInteger(Binder& binder) : in(binder.in<int64_t>("in")) {}
  Status tick(Context&) override {
    global_sink += *in;
    return Status::Success;
  }
};

}  // namespace

const kodama::Registry& registry() {
  static const kodama::Registry registry = [] {
    kodama::Registry registry;
    registry.add<Noop>("Noop");
    registry.add<Running>("Running");
    registry.add<ReadInteger>("ReadInteger");
    registry.add("IsPositive", [](Binder& binder) { return std::make_unique<IsPositive>(binder, true); });
    registry.add("IsPositiveImpure", [](Binder& binder) { return std::make_unique<IsPositive>(binder, false); });
    return registry;
  }();
  return registry;
}

}  // namespace kodama_engine

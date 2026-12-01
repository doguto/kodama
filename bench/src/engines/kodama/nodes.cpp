#include "engines/kodama/nodes.hpp"

#include <kodama/blackboard/port.hpp>
#include <kodama/core/status.hpp>
#include <kodama/node/binder.hpp>
#include <kodama/node/context.hpp>
#include <kodama/node/leaf.hpp>
#include <kodama/node/registry.hpp>

#include <memory>

#include "common/alloc_counter.hpp"

namespace kd {
namespace {

using kodama::Binder;
using kodama::Ctx;
using kodama::Status;

struct Noop : kodama::Leaf {
  Noop(Binder&) {}
  Status tick(Ctx&) override {
    g_sink = g_sink + 1;
    return Status::Success;
  }
};

struct Running : kodama::Leaf {
  Running(Binder&) {}
  Status tick(Ctx&) override { return Status::Running; }
};

struct IsPositive : kodama::Leaf {
  kodama::In<int> x;
  IsPositive(Binder& b, bool pure) : x(b.in<int>("x")) { b.set_pure(pure); }
  Status tick(Ctx&) override { return *x > 0 ? Status::Success : Status::Failure; }
};

struct ReadInt : kodama::Leaf {
  kodama::In<int> in;
  ReadInt(Binder& b) : in(b.in<int>("in")) {}
  Status tick(Ctx&) override {
    g_sink += *in;
    return Status::Success;
  }
};

}  // namespace

const kodama::Registry& registry() {
  static const kodama::Registry r = [] {
    kodama::Registry r;
    r.add<Noop>("Noop");
    r.add<Running>("Running");
    r.add<ReadInt>("ReadInt");
    r.add("IsPositive", [](Binder& b) { return std::make_unique<IsPositive>(b, true); });
    r.add("IsPositiveImpure", [](Binder& b) { return std::make_unique<IsPositive>(b, false); });
    return r;
  }();
  return r;
}

}  // namespace kd

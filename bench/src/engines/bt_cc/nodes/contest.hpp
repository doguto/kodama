#pragma once
#include <bt.h>

#include <cstdint>
#include <vector>

#include "common/contest_world.hpp"
#include "engines/bt_cc/nodes/world_access.hpp"

// 独自ロボコンの葉. bt.cc には halt がないので、中断されて前の tick に tick されなかったときは最初からやり直す
namespace bt_cc_engine::contest {

using ::contest::Assign;
using ::contest::Value;

struct Counting : bt::NodeBlob {
  int64_t elapsed = 0;
};

inline bool resumed_after_gap(const bt::NodeBlob* blob, const bt::Context& context) { return blob->lastSeq + 1 != context.seq; }

// 条件をすべて満たせば成功
struct Conditions : bt::ConditionNode {
  explicit Conditions(std::vector<::contest::Check> checks) : checks(std::move(checks)) {}
  std::vector<::contest::Check> checks;

  bool Check(const bt::Context& context) override {
    const World& world = world_of(context);
    for (const auto& check : checks)
      if (!check.test(world)) return false;
    return true;
  }
};

// ticks tick かけて終わる動作. hold が 0 でない間は進まない
struct Work : bt::ActionNode {
  Work(Value ticks, Value hold, bool has_hold) : ticks(ticks), hold(hold), has_hold(has_hold) {}
  Value ticks, hold;
  bool has_hold;

  bt::NodeBlob* GetNodeBlob() const override { return GetNodeBlobHelper<Counting>(); }

  bt::Status Update(const bt::Context& context) override {
    Counting* blob = GetNodeBlobHelper<Counting>();
    if (resumed_after_gap(blob, context)) blob->elapsed = 0;
    const World& world = world_of(context);
    if (has_hold && hold.get(world) != 0) return bt::Status::RUNNING;
    if (++blob->elapsed < ticks.get(world)) return bt::Status::RUNNING;
    blob->elapsed = 0;
    return bt::Status::SUCCESS;
  }
};

// flag が正になるまで待つ. budget tick 待っても来なければ失敗
struct WaitFor : bt::ActionNode {
  WaitFor(std::size_t flag, int64_t budget) : flag(flag), budget(budget) {}
  std::size_t flag;
  int64_t budget;

  bt::NodeBlob* GetNodeBlob() const override { return GetNodeBlobHelper<Counting>(); }

  bt::Status Update(const bt::Context& context) override {
    Counting* blob = GetNodeBlobHelper<Counting>();
    if (resumed_after_gap(blob, context)) blob->elapsed = 0;
    if (world_of(context)[flag] > 0) {
      blob->elapsed = 0;
      return bt::Status::SUCCESS;
    }
    if (++blob->elapsed < budget) return bt::Status::RUNNING;
    blob->elapsed = 0;
    return bt::Status::FAILURE;
  }
};

// ticks tick かけて試し、1回おきに失敗する
struct Try : bt::ActionNode {
  struct Blob : bt::NodeBlob {
    int64_t elapsed = 0;
    int64_t attempts = 0;
  };

  explicit Try(int64_t ticks) : ticks(ticks) {}
  int64_t ticks;

  bt::NodeBlob* GetNodeBlob() const override { return GetNodeBlobHelper<Blob>(); }

  bt::Status Update(const bt::Context& context) override {
    Blob* blob = GetNodeBlobHelper<Blob>();
    if (resumed_after_gap(blob, context)) blob->elapsed = 0;
    if (++blob->elapsed < ticks) return bt::Status::RUNNING;
    blob->elapsed = 0;
    return ++blob->attempts % 2 == 1 ? bt::Status::FAILURE : bt::Status::SUCCESS;
  }
};

// level を 1 tick に 1 ずつ上げ、target に届いたら終わる
struct ChargeTo : bt::ActionNode {
  ChargeTo(std::size_t level, int64_t target) : level(level), target(target) {}
  std::size_t level;
  int64_t target;

  bt::Status Update(const bt::Context& context) override {
    int64_t& value = world_of(context)[level];
    return ++value >= target ? bt::Status::SUCCESS : bt::Status::RUNNING;
  }
};

// すぐ終わる計算. out = (a * 7 + b) % mod
struct Compute : bt::ActionNode {
  Compute(std::size_t out, Value a, Value b, int64_t mod) : out(out), a(a), b(b), mod(mod) {}
  std::size_t out;
  Value a, b;
  int64_t mod;

  bt::Status Update(const bt::Context& context) override {
    World& world = world_of(context);
    world[out] = (a.get(world) * 7 + b.get(world)) % mod;
    return bt::Status::SUCCESS;
  }
};

// すぐ終わる代入（kodama・BT.CPP の Script に当たる）
struct Set : bt::ActionNode {
  explicit Set(std::vector<Assign> assignments) : assignments(std::move(assignments)) {}
  std::vector<Assign> assignments;

  bt::Status Update(const bt::Context& context) override {
    World& world = world_of(context);
    for (const auto& assignment : assignments) assignment.apply(world);
    return bt::Status::SUCCESS;
  }
};

}  // namespace bt_cc_engine::contest

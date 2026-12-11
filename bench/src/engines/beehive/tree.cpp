#include "engines/beehive/tree.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/alloc_counter.hpp"
#include "common/contest_world.hpp"

using beehive::Builder;
using beehive::Status;

namespace beehive_engine {
namespace {

Status noop(World&) { return Status::SUCCESS; }
Status running(World&) { return Status::RUNNING; }

auto is_positive(std::size_t value) {
  return [value](World& world) { return world[value] > 0; };
}

// 入ってから limit 回目の tick で Success. beehive の葉には入ったときの通知がないので、
// 前の tick に続けて呼ばれていなければ（中断されたか、終わったあとか）最初から数える
auto counter(int64_t limit) {
  return [limit, count = int64_t{ 0 }, last_tick = uint64_t{ 0 }](World& world) mutable {
    if (last_tick + 1 != world.tick) count = 0;
    last_tick = world.tick;
    if (++count < limit) return Status::RUNNING;
    count = 0;
    return Status::SUCCESS;
  };
}

using Branch = beehive::BuilderBase<World, std::allocator<beehive::Node<World>>>;

// 前の tick に続けて呼ばれていなければ（中断されたか、終わったあとか）true. beehive の葉には入ったときの通知がない
struct Entry {
  uint64_t last_tick = 0;

  bool fresh(const World& world) {
    const bool gap = last_tick + 1 != world.tick;
    last_tick = world.tick;
    return gap;
  }
};

// Running を返しうる葉
bool can_run(const contest::Node& node) { return node.kind == "work" || node.kind == "wait" || node.kind == "try" || node.kind == "charge"; }

// beehive は一番外側の合成ノードの再開位置しか持たない. Running を返しうる葉が、一番外側の Sequence の直下にしかないか
bool resumable(const contest::Node& body) {
  std::function<bool(const contest::Node&)> instant = [&](const contest::Node& node) {
    if (can_run(node)) return false;
    for (const auto& child : node.children)
      if (!instant(*child)) return false;
    return true;
  };
  if (body.kind != "seq") return false;
  for (const auto& child : body.children)
    if (!can_run(*child) && !instant(*child)) return false;
  return true;
}

void add(Branch& parent, const contest::Node& node, World& world) {
  using namespace contest;
  const std::string& kind = node.kind;
  if (kind == "seq" || kind == "sel" || kind == "if") {
    Branch branch = kind == "sel" ? parent.selector() : parent.sequence();
    if (kind == "if") {
      branch.leaf([checks = values_of(world, node.conditions)](World& world) { return all_true(world, checks); });
    }
    for (const auto& child : node.children) add(branch, *child, world);
    branch.end();
  } else if (kind == "work") {
    const Value ticks = value_of(world, node.ticks);
    const bool has_hold = !node.key.empty();
    const std::size_t hold = has_hold ? world.index(node.key) : 0;
    parent.leaf([ticks, has_hold, hold, entry = Entry{}, elapsed = int64_t{ 0 }](World& world) mutable {
      if (entry.fresh(world)) elapsed = 0;
      if (has_hold && world[hold] != 0) return Status::RUNNING;
      if (++elapsed < ticks.get(world)) return Status::RUNNING;
      elapsed = 0;
      return Status::SUCCESS;
    });
  } else if (kind == "wait") {
    parent.leaf([flag = world.index(node.key), budget = node.number, entry = Entry{}, waited = int64_t{ 0 }](World& world) mutable {
      if (entry.fresh(world)) waited = 0;
      if (world[flag] > 0) {
        waited = 0;
        return Status::SUCCESS;
      }
      if (++waited < budget) return Status::RUNNING;
      waited = 0;
      return Status::FAILURE;
    });
  } else if (kind == "compute") {
    parent.leaf([out = world.index(node.key), a = value_of(world, node.a), b = value_of(world, node.b), mod = node.number](World& world) {
      world[out] = (a.get(world) * 7 + b.get(world)) % mod;
      return Status::SUCCESS;
    });
  } else if (kind == "set") {
    std::vector<Assign> assignments;
    for (const auto& assignment : node.assignments) assignments.push_back(assign_of(world, assignment));
    parent.leaf([assignments](World& world) {
      for (const auto& assignment : assignments) assignment.apply(world);
      return Status::SUCCESS;
    });
  } else {
    throw std::runtime_error("beehive: unsupported node " + kind);
  }
}

}  // namespace

bool Tree::build(const std::string& group, const std::string& label, int size) {
  // 1つのツリーを、Running なら次の tick に続きから回す
  auto resume = [this](beehive::Tree<World> tree) {
    auto shared = std::make_shared<beehive::Tree<World>>(std::move(tree));
    tick_ = [this, shared, state = shared->make_state()]() mutable { return shared->process(state, world_); };
  };

  if (group == "leaf") {
    resume(Builder<World>{}.leaf(&noop).build());
  } else if (group == "wide") {
    Builder<World> builder;
    auto sequence = builder.sequence();
    for (int index = 0; index < size; index++) sequence.leaf(&noop);
    sequence.end();
    resume(builder.build());
  } else if (group == "depth" && label == "Sequence") {
    auto tree = Builder<World>{}.leaf(&running).build();
    for (int depth = 0; depth < size; depth++) tree = Builder<World>{}.sequence().tree(tree).end().build();
    resume(std::move(tree));
  } else if (group == "depth" && label == "Check") {
    // 各段の最初の子を条件にした Sequence の入れ子. 再開位置を持たせず、毎 tick 根から評価し直す
    auto tree = Builder<World>{}.leaf(&running).build();
    for (int depth = 0; depth < size; depth++)
      tree = Builder<World>{}.sequence().leaf(is_positive(world_.index("x"))).tree(tree).end().build();
    auto shared = std::make_shared<beehive::Tree<World>>(std::move(tree));
    tick_ = [this, shared] { return shared->process(world_); };
  } else if (group == "script") {
    // kodama・BT.CPP の Script "x += 1" に当たる. beehive にはスクリプトがないので C++ で書く
    Builder<World> builder;
    auto sequence = builder.sequence();
    for (int index = 0; index < size; index++)
      sequence.leaf([x = world_.index("x")](World& world) {
        world[x] += 1;
        return Status::SUCCESS;
      });
    sequence.end();
    resume(builder.build());
  } else if (group == "subtree") {
    // tree() で別のツリーを N 段埋め込み、先端の葉が x を読む. beehive のツリーは引数を取らないので、x は World の添字で渡す
    auto tree = Builder<World>{}
                    .leaf([x = world_.index("x")](World& world) {
                      global_sink += world[x];
                      return Status::RUNNING;
                    })
                    .build();
    for (int depth = 0; depth < size; depth++) tree = Builder<World>{}.tree(tree).build();
    resume(std::move(tree));
  } else if (group == "robot") {
    auto conditions = [&](const std::string& prefix, int count) {
      Builder<World> builder;
      auto sequence = builder.sequence();
      for (int index = 0; index < count; index++) sequence.leaf(is_positive(world_.index(prefix + std::to_string(index))));
      sequence.end();
      return std::make_shared<beehive::Tree<World>>(builder.build());
    };
    auto emergency = conditions("e", 10);
    auto task = conditions("c", 20);

    Builder<World> builder;
    auto steps = builder.sequence();
    for (int index = 0; index < 30; index++) steps.leaf(counter(10));
    steps.end();
    auto work = std::make_shared<beehive::Tree<World>>(builder.build());

    // BT.CPP の ReactiveFallback[緊急停止, 作業, 待機] に当たる. 緊急停止か条件が崩れたら、作業は最初からやり直す
    tick_ = [this, emergency, task, work, state = work->make_state()]() mutable {
      if (emergency->process(world_) == Status::SUCCESS || task->process(world_) != Status::SUCCESS) {
        state = work->make_state();
        return Status::RUNNING;
      }
      if (work->process(state, world_) != Status::RUNNING) state = work->make_state();
      return Status::RUNNING;
    };
  } else if (contest::is_contest(group)) {
    return build_contest(contest::load(group));
  } else {
    return false;
  }
  return true;
}

// 独自ロボコン. 一番外側の guard は別のツリーに分けて毎 tick 先に確かめ、崩れたら本体を最初からやり直す.
// 入れ子の合成ノードを途中から再開できないので、Running を返しうる葉が本体の直下にしかないルールだけ組み立てる
bool Tree::build_contest(const contest::Spec& spec) {
  const contest::Node* body = spec.root.get();
  std::vector<contest::Check> guard;
  if (body->kind == "guard") {
    guard = contest::values_of(world_, body->conditions);
    body = body->children[0].get();
  }
  if (!resumable(*body)) return false;

  Builder<World> builder;
  {
    Branch sequence = builder.sequence();
    for (const auto& child : body->children) add(sequence, *child, world_);
    sequence.end();
  }
  auto tree = std::make_shared<beehive::Tree<World>>(builder.build());

  tick_ = [this, tree, guard, state = tree->make_state()]() mutable {
    if (!contest::all_true(world_, guard)) {
      state = tree->make_state();
      return Status::FAILURE;
    }
    const Status status = tree->process(state, world_);
    if (status != Status::RUNNING) state = tree->make_state();
    return status;
  };
  return true;
}

}  // namespace beehive_engine

#include "engines/beehive/tree.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/alloc_counter.hpp"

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
  } else {
    return false;
  }
  return true;
}

}  // namespace beehive_engine

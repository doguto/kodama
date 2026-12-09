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
  using SharedTree = std::shared_ptr<beehive::Tree<World>>;

  // 1つのツリーを、Running なら次の tick に続きから回す
  auto resume = [this](beehive::Tree<World> tree) {
    auto shared = std::make_shared<beehive::Tree<World>>(std::move(tree));
    tick_ = [this, shared, state = shared->make_state()]() mutable { shared->process(state, world_); };
  };
  // BT.CPP の ReactiveSequence[条件, 作業] に当たる. 条件が崩れたら、作業は最初からやり直す
  auto guarded = [this](SharedTree guard, SharedTree action) {
    tick_ = [this, guard, action, state = action->make_state()]() mutable {
      if (guard->process(world_) != Status::SUCCESS) {
        state = action->make_state();
        return;
      }
      if (action->process(state, world_) != Status::RUNNING) state = action->make_state();
    };
  };

  if (group == "traverse" && label == "Leaf") {
    resume(Builder<World>{}.leaf(&noop).build());
  } else if (group == "traverse" && label == "Wide") {
    Builder<World> builder;
    auto sequence = builder.sequence();
    for (int index = 0; index < size; index++) sequence.leaf(&noop);
    sequence.end();
    resume(builder.build());
  } else if ((group == "traverse" || group == "resume") && label == "Deep") {
    auto tree = Builder<World>{}.leaf(group == "traverse" ? &noop : &running).build();
    for (int depth = 0; depth < size; depth++) tree = Builder<World>{}.sequence().tree(tree).end().build();
    resume(std::move(tree));
  } else if (group == "guard" && label == "Sequence") {
    Builder<World> builder;
    auto sequence = builder.sequence();
    for (int index = 0; index < size; index++) sequence.leaf(is_positive(world_.index("x")));
    sequence.leaf(&running);
    sequence.end();
    resume(builder.build());
  } else if (group == "guard" && label == "Reactive") {
    Builder<World> builder;
    auto conditions = builder.sequence();
    for (int index = 0; index < size; index++) conditions.leaf(is_positive(world_.index("x")));
    conditions.end();
    guarded(std::make_shared<beehive::Tree<World>>(builder.build()),
            std::make_shared<beehive::Tree<World>>(Builder<World>{}.leaf(&running).build()));
  } else if (group == "port" && label == "ReadBlackboard") {
    resume(Builder<World>{}
               .leaf([in = world_.index("k")](World& world) {
                 global_sink += world[in];
                 return Status::SUCCESS;
               })
               .build());
  } else if (group == "port" && label == "Write") {
    resume(Builder<World>{}
               .leaf([out = world_.index("written"), count = int64_t{ 0 }](World& world) mutable {
                 world[out] = ++count;
                 return Status::SUCCESS;
               })
               .build());
  } else if (group == "lifecycle" && label == "StartAndSucceed") {
    resume(Builder<World>{}.leaf(counter(1)).build());
  } else if (group == "lifecycle" && label == "Halt") {
    auto alternate = [succeeded = false](World&) mutable { return succeeded = !succeeded; };
    guarded(std::make_shared<beehive::Tree<World>>(Builder<World>{}.leaf(alternate).build()),
            std::make_shared<beehive::Tree<World>>(Builder<World>{}.leaf(&running).build()));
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
        return;
      }
      if (work->process(state, world_) != Status::RUNNING) state = work->make_state();
    };
  } else {
    return false;
  }
  return true;
}

}  // namespace beehive_engine

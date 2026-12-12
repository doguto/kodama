#include "engines/beehive/tree.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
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
  } else {
    return false;
  }
  return true;
}

}  // namespace beehive_engine

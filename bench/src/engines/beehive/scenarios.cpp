#include "engines/beehive/scenarios.hpp"

#include <beehive/beehive.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "scenarios/blackboard.hpp"
#include "scenarios/run.hpp"

using beehive::Status;

// beehive の TreeState は再開位置を1つ（一番外側の合成ノードの分）しか持たず、入れ子の Sequence の中で Running になった
// 葉を途中から再開できない. 平らな Sequence で書けるルール（射的・ライントレース配送）だけを作る.
// 毎 tick 確かめる条件は、README の勧めどおり別のツリー（安全確認のツリー）に分け、崩れたら本体を最初からやり直す
namespace beehive_engine {
namespace {

using scenario::GoalStatus;

struct Context {
  scenario::Robot& robot;
  scenario::Blackboard& bb;
  uint64_t tick = 0;
};

using Builder = beehive::Builder<Context>;

Status status_of(GoalStatus status) {
  switch (status) {
    case GoalStatus::Running: return Status::RUNNING;
    case GoalStatus::Succeeded: return Status::SUCCESS;
    default: return Status::FAILURE;
  }
}

// アクションサーバーへゴールを送り、終わるまで待つ葉. beehive の葉には入ったときの通知も halt もないので、
// 前の tick に続けて呼ばれていなければ（最初から、または中断されて入り直したら）ゴールを送り直す
template <class Send, class Poll>
auto action(Send send, Poll poll) {
  return [send, poll, goal = std::optional<uint64_t>{}, last_tick = uint64_t{ 0 }](Context& context) mutable {
    if (!goal || last_tick + 1 != context.tick) goal = send(context);
    last_tick = context.tick;
    const Status status = status_of(poll(context, *goal));
    if (status != Status::RUNNING) goal.reset();
    return status;
  };
}

auto navigate_to(std::string goal) {
  return action([goal](Context& context) { return context.robot.navigate(goal); },
                [](Context& context, uint64_t id) { return context.robot.navigation(id); });
}

auto aim() {
  return action([](Context& context) { return context.robot.aim(context.bb.target); },
                [](Context& context, uint64_t id) { return context.robot.arm(id); });
}

// センサの値が立つまで待つ
auto wait_for(bool scenario::Blackboard::*signal) {
  return [signal](Context& context) { return context.bb.*signal ? Status::SUCCESS : Status::RUNNING; };
}

// グリッパーのサービスを呼ぶ. 滑ったら3回まで試す
bool grasp(Context& context) {
  for (int attempt = 0; attempt < 3; attempt++)
    if (context.robot.grasp()) return true;
  return false;
}

void release(Context& context) { context.robot.release(); }
void shoot(Context& context) { context.robot.shoot(); }
void detect_target(Context& context) { context.bb.target = context.robot.detect_target(); }

beehive::Tree<Context> shooter() {
  return Builder{}
      .sequence()
      .leaf(wait_for(&scenario::Blackboard::loaded))
      .void_leaf(&detect_target)
      .leaf(aim())
      .void_leaf(&shoot)
      .end()
      .build();
}

// スタートへ戻ってバトンをつかみ、3つのチェックポイントで信号を待ってゴールに置く
beehive::Tree<Context> relay() {
  return Builder{}
      .sequence()
      .leaf(navigate_to("start"))
      .leaf(wait_for(&scenario::Blackboard::baton))
      .leaf(&grasp)
      .leaf(navigate_to("checkpoint1"))
      .leaf(wait_for(&scenario::Blackboard::green))
      .leaf(navigate_to("checkpoint2"))
      .leaf(wait_for(&scenario::Blackboard::green))
      .leaf(navigate_to("checkpoint3"))
      .leaf(wait_for(&scenario::Blackboard::green))
      .leaf(navigate_to("goal"))
      .void_leaf(&release)
      .end()
      .build();
}

}  // namespace

std::optional<Latency> run_scenario(scenario::Rule rule) {
  scenario::Robot robot(rule);
  scenario::Blackboard bb;
  Context context{ robot, bb };

  std::optional<beehive::Tree<Context>> main;
  std::optional<beehive::Tree<Context>> safety;
  switch (rule) {
    case scenario::Rule::Shooter:
      main = shooter();
      safety = Builder{}.leaf([](Context& context) { return !context.bb.emergency; }).build();
      break;
    case scenario::Rule::Relay:
      main = relay();
      safety = Builder{}.leaf([](Context& context) { return !context.bb.time_up; }).build();
      break;
    default:
      return std::nullopt;
  }
  auto state = main->make_state();

  return scenario::run(
      scenario::rule_names[static_cast<int>(rule)], "beehive", robot,
      [&] {
        ++context.tick;
        if (safety->process(context) != Status::SUCCESS) {
          state = main->make_state();
          return;
        }
        if (main->process(state, context) != Status::RUNNING) state = main->make_state();
      },
      // 購読コールバックからメンバー変数に書く
      [&](const std::vector<scenario::Reading>& readings) { bb.update(readings); });
}

}  // namespace beehive_engine

#include "engines/bt_cc/scenarios.hpp"

#include <bt.h>

#include <chrono>
#include <string>

#include "engines/bt_cc/nodes/restart_after_interruption.hpp"
#include "engines/bt_cc/robot/aim.hpp"
#include "engines/bt_cc/robot/charge.hpp"
#include "engines/bt_cc/robot/detect.hpp"
#include "engines/bt_cc/robot/gripper.hpp"
#include "engines/bt_cc/robot/navigate_to.hpp"
#include "engines/bt_cc/robot/script.hpp"
#include "engines/bt_cc/robot/wait_for.hpp"
#include "scenarios/blackboard.hpp"
#include "scenarios/run.hpp"

using namespace std::chrono_literals;

// bt.cc の Sequence・Selector は毎 tick 先頭の子から評価し直す（kodama の While、BT.CPP の ReactiveSequence に当たる）.
// 途中から再開するのは StatefulSequence・StatefulSelector. bt.cc には halt がないので、中断されうる
// Stateful の合成ノードと Retry には RestartAfterInterruption を被せ、入り直したら最初からやり直す.
// Retry(n) は失敗のあと n 回やり直す. kodama・BT.CPP の「3回まで試す」は Retry(2).
// 根は Repeat(-1) で包み、止まらずに回り続ける（kodama・BT.CPP の KeepRunningUntilFailure + ForceSuccess）.
// 失敗を成功に変えるのは「最後に true の Condition を置いた Selector」. bt.cc の ForceSuccess は子の Update を直に呼び、
// 子の OnEnter・OnTerminate を飛ばすので、Stateful の合成ノードが周回ごとに初期化されない
namespace bt_cc_engine {
namespace {

using namespace robot;
using scenario::Blackboard;
using scenario::Robot;

bt::Tree shooter(Robot& robot, Blackboard& bb) {
  bt::Tree root("Shooter");
  root.Repeat(-1)
      ._().Selector()
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return !bb.emergency; })
      ._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._().StatefulSequence()
      ._()._()._()._()._().Action<WaitFor>(&bb.loaded)
      ._()._()._()._()._().Action<DetectTarget>(&robot, &bb.target)
      ._()._()._()._()._().Action<Aim>(&robot, &bb.target)
      ._()._()._()._()._().Action<Shoot>(&robot)
      ._()._().Condition([](const bt::Context&) { return true; })  // 失敗しても次の周回へ
      .End();
  return root;
}

// 次のチェックポイントまでライントレースし、信号が青になるのを待つ
bt::Tree leg(Robot& robot, Blackboard& bb, const std::string& checkpoint) {
  bt::Tree tree("Leg");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<LineTrace>(&robot, checkpoint)
      ._()._().Action<WaitFor>(&bb.green)
      .End();
  return tree;
}

bt::Tree relay(Robot& robot, Blackboard& bb) {
  bt::Tree root("Relay");
  root.Repeat(-1)
      ._().Selector()
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return !bb.time_up; })
      ._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._().StatefulSequence()
      ._()._()._()._()._().Action<NavigateTo>(&robot, "start")
      ._()._()._()._()._().Action<WaitFor>(&bb.baton)
      ._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._().Retry(2, 0ms)
      ._()._()._()._()._()._()._().Action<Grasp>(&robot)
      ._()._()._()._()._().Subtree(leg(robot, bb, "checkpoint1"))
      ._()._()._()._()._().Subtree(leg(robot, bb, "checkpoint2"))
      ._()._()._()._()._().Subtree(leg(robot, bb, "checkpoint3"))
      ._()._()._()._()._().Action<LineTrace>(&robot, "goal")
      ._()._()._()._()._().Action<Release>(&robot)
      ._()._().Condition([](const bt::Context&) { return true; })  // 失敗しても次の周回へ
      .End();
  return root;
}

// ゾーンへ行き、玉があれば拾ってゴールに置く
bt::Tree collect(Robot& robot, bool& ball, const std::string& zone) {
  bt::Tree tree("Collect");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<NavigateTo>(&robot, zone)
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().Condition([&](const bt::Context&) { return !ball; })
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._().Retry(2, 0ms)
      ._()._()._()._()._()._()._()._().Action<Grasp>(&robot)
      ._()._()._()._()._()._().Action<Run>([&] { ball = false; })
      ._()._()._()._()._()._().Action<NavigateTo>(&robot, "goal")
      ._()._()._()._()._()._().Action<Release>(&robot)
      .End();
  return tree;
}

bt::Tree recharge(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Recharge");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<NavigateTo>(&robot, "dock")
      ._()._().Action<Charge>(&robot, &bb.battery, 90)
      .End();
  return tree;
}

bt::Tree collector(Robot& robot, Blackboard& bb) {
  bt::Tree root("Collector");
  root.Repeat(-1)
      ._().Selector()
      ._()._().StatefulSelector()
      ._()._()._().Sequence()
      ._()._()._()._().Condition([&](const bt::Context&) { return bb.battery >= 30; })
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Subtree(collect(robot, bb.ball[0], "zone_a"))
      ._()._()._()._()._()._().Subtree(collect(robot, bb.ball[1], "zone_b"))
      ._()._()._()._()._()._().Subtree(collect(robot, bb.ball[2], "zone_c"))
      ._()._()._()._()._()._().Subtree(collect(robot, bb.ball[3], "zone_d"))
      ._()._()._().Subtree(recharge(robot, bb))
      ._()._().Condition([](const bt::Context&) { return true; })  // 失敗しても次の周回へ
      .End();
  return root;
}

// フィーダーへ行ってブロックをつかむ. 詰まっていたら横のボタンを押して直す. つかめたことをセンサで確かめる
bt::Tree pick(Robot& robot, Blackboard& bb, const std::string& feeder, const std::string& button, bool& block, bool& jam) {
  bt::Tree tree("Pick");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulParallel()
      ._()._()._()._().Action<NavigateTo>(&robot, feeder)
      ._()._()._()._().Action<MoveArm>(&robot, "pick")
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().Condition([&](const bt::Context&) { return !jam; })
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Action<NavigateTo>(&robot, button)
      ._()._()._()._()._()._().Action<MoveArm>(&robot, "press")
      ._()._()._()._()._()._().Action<WaitFor>(&jam, false)
      ._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._().StatefulParallel()
      ._()._()._()._()._()._()._()._().Action<NavigateTo>(&robot, feeder)
      ._()._()._()._()._()._()._()._().Action<MoveArm>(&robot, "pick")
      // 待っている間に詰まったら、やり直す
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return !jam; })
      ._()._()._().Action<WaitFor>(&block)
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().Retry(2, 0ms)
      ._()._()._()._().Action<Grasp>(&robot)
      ._()._().Action<WaitFor>(&bb.holding)
      .End();
  return tree;
}

// 色を見る. 分からなければ手首を回して見直す（2回まで）
bt::Tree identify(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Identify");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<DetectColor>(&robot, &bb.color)
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().Condition([&](const bt::Context&) { return bb.color != "unknown"; })
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Action<MoveArm>(&robot, "rotate")
      ._()._()._()._()._()._().Action<DetectColor>(&robot, &bb.color)
      ._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._().StatefulSelector()
      ._()._()._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.color != "unknown"; })
      ._()._()._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._()._()._()._()._().Action<MoveArm>(&robot, "rotate")
      ._()._()._()._()._()._()._()._()._()._().Action<DetectColor>(&robot, &bb.color)
      .End();
  return tree;
}

// 満杯の箱を置き場へ戻し、空き箱を持ってきて置く. 空き箱がなければ補充を待つ
bt::Tree swap_bin(Robot& robot, Blackboard& bb, int64_t& count, const std::string& bin) {
  bt::Tree tree("SwapBin");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<MoveArm>(&robot, "take_bin")
      ._()._().Action<NavigateTo>(&robot, "bin_storage")
      ._()._().Action<MoveArm>(&robot, "put_bin")
      ._()._().Action<WaitFor>(&bb.spare)
      ._()._().Action<MoveArm>(&robot, "take_bin")
      ._()._().Action<NavigateTo>(&robot, bin)
      ._()._().Action<MoveArm>(&robot, "put_bin")
      ._()._().Action<MoveArm>(&robot, "place")
      ._()._().Action<Run>([&] { count = 0; })
      .End();
  return tree;
}

// 箱へ運んで入れる. 満杯なら取り替えてから入れる. 運んでいる間に落としたらやめる. 入れたら、手を離れたことをセンサで確かめる
bt::Tree place(Robot& robot, Blackboard& bb, int64_t& count, const std::string& bin, int64_t capacity) {
  bt::Tree tree("Place");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return bb.holding; })
      ._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._().StatefulSequence()
      ._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._().StatefulParallel()
      ._()._()._()._()._()._()._().Action<NavigateTo>(&robot, bin)
      ._()._()._()._()._()._()._().Action<MoveArm>(&robot, "place")
      ._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._().StatefulSelector()
      ._()._()._()._()._()._()._().Condition([&count, capacity](const bt::Context&) { return count < capacity; })
      ._()._()._()._()._()._()._().Subtree(swap_bin(robot, bb, count, bin))
      ._()._().Action<Release>(&robot)
      ._()._().Action<Run>([&] { count += 1; })
      ._()._().Action<WaitFor>(&bb.holding, false)
      .End();
  return tree;
}

// 不良品の箱に捨てる. この箱は満杯にならない
bt::Tree reject(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Reject");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return bb.holding; })
      ._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._().StatefulParallel()
      ._()._()._()._()._().Action<NavigateTo>(&robot, "reject_bin")
      ._()._()._()._()._().Action<MoveArm>(&robot, "place")
      ._()._().Action<Release>(&robot)
      ._()._().Action<WaitFor>(&bb.holding, false)
      .End();
  return tree;
}

// ブロックを持っていたら不良品の箱に置いてから、充電場所へ行って充電する
bt::Tree unload_and_recharge(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Recharge");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().Condition([&](const bt::Context&) { return !bb.holding; })
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Action<NavigateTo>(&robot, "reject_bin")
      ._()._()._()._()._()._().Action<Release>(&robot)
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulParallel()
      ._()._()._()._().Action<NavigateTo>(&robot, "dock")
      ._()._()._()._().Action<MoveArm>(&robot, "stow")
      ._()._().Action<Charge>(&robot, &bb.battery, 90)
      .End();
  return tree;
}

// ブロックを1つ受け取り、色を見て箱に入れる
bt::Tree sort(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Sort");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      // 詰まっていないフィーダーにブロックがあればそこへ（A が先）. なければ A で待つ
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.block_a && !bb.jam_a; })
      ._()._()._()._()._()._().Subtree(pick(robot, bb, "feeder_a", "feeder_a_button", bb.block_a, bb.jam_a))
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.block_b && !bb.jam_b; })
      ._()._()._()._()._()._().Subtree(pick(robot, bb, "feeder_b", "feeder_b_button", bb.block_b, bb.jam_b))
      ._()._()._()._().Subtree(pick(robot, bb, "feeder_a", "feeder_a_button", bb.block_a, bb.jam_a))
      ._()._().Subtree(identify(robot, bb))
      // ボーナス色が変わると、審判がボーナス箱を空にする
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().Condition([&](const bt::Context&) { return bb.bonus == bb.last_bonus; })
      ._()._()._()._().Action<Run>([&] {
        bb.last_bonus = bb.bonus;
        bb.count[4] = 0;
      })
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().StatefulSelector()
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.color == bb.bonus && bb.count[4] < 4; })
      ._()._()._()._()._()._().Subtree(place(robot, bb, bb.count[4], "bonus_bin", 4))
      ._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._().StatefulSwitch()
      ._()._()._()._()._()._().Case([&](const bt::Context&) { return bb.color == "red"; })
      ._()._()._()._()._()._()._().Subtree(place(robot, bb, bb.count[0], "red_bin", 8))
      ._()._()._()._()._()._().Case([&](const bt::Context&) { return bb.color == "green"; })
      ._()._()._()._()._()._()._().Subtree(place(robot, bb, bb.count[1], "green_bin", 8))
      ._()._()._()._()._()._().Case([&](const bt::Context&) { return bb.color == "blue"; })
      ._()._()._()._()._()._()._().Subtree(place(robot, bb, bb.count[2], "blue_bin", 8))
      ._()._()._()._()._()._().Case([&](const bt::Context&) { return bb.color == "yellow"; })
      ._()._()._()._()._()._()._().Subtree(place(robot, bb, bb.count[3], "yellow_bin", 8))
      ._()._()._()._()._()._().Case([&](const bt::Context&) { return bb.color == "black"; })
      ._()._()._()._()._()._()._().Subtree(reject(robot, bb))
      // 認識できなかったもの
      ._()._()._()._()._()._().Subtree(reject(robot, bb))
      .End();
  return tree;
}

bt::Tree sorter(Robot& robot, Blackboard& bb) {
  bt::Tree root("Sorter");
  root.Repeat(-1)
      ._().Selector()
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return !bb.emergency; })
      ._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._().StatefulSelector()
      // タイムアウト. start へ戻り、解除されるまで待つ. アームは移動中にしまう
      ._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.timeout; })
      ._()._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._()._().StatefulParallel()
      ._()._()._()._()._()._()._()._()._().Action<NavigateTo>(&robot, "start")
      ._()._()._()._()._()._()._()._()._().Action<MoveArm>(&robot, "stow")
      ._()._()._()._()._()._()._().Action<WaitFor>(&bb.timeout, false)
      // 電池が減ったら、90 まで充電する. 入ったら充電し終わるまで続ける
      ._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.battery < 30; })
      ._()._()._()._()._()._()._().Subtree(unload_and_recharge(robot, bb))
      // タイムアウトになるか電池が減ったら、作業を中断する
      ._()._()._()._()._().Sequence()
      ._()._()._()._()._()._().Condition([&](const bt::Context&) { return !bb.timeout; })
      ._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.battery >= 30; })
      ._()._()._()._()._()._().Subtree(sort(robot, bb))
      ._()._().Condition([](const bt::Context&) { return true; })  // 失敗しても次の周回へ
      .End();
  return root;
}

// 自動フェーズ. 決まったルートで2球撃つ
bt::Tree autonomous(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Autonomous");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<NavigateTo>(&robot, "auto_spot_1")
      ._()._().Action<DetectTarget>(&robot, &bb.target)
      ._()._().Action<Aim>(&robot, &bb.target)
      ._()._().Action<Shoot>(&robot)
      ._()._().Action<NavigateTo>(&robot, "auto_ball")
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().Retry(2, 0ms)
      ._()._()._()._().Action<Grasp>(&robot)
      ._()._().Action<NavigateTo>(&robot, "auto_spot_2")
      ._()._().Action<DetectTarget>(&robot, &bb.target)
      ._()._().Action<Aim>(&robot, &bb.target)
      ._()._().Action<Shoot>(&robot)
      ._()._().Action<Run>([&] { bb.auto_done = true; })
      .End();
  return tree;
}

// ゾーンへライントレースし、玉を拾う
bt::Tree pick_up(Robot& robot, bool& ball, const std::string& zone) {
  bt::Tree tree("Collect");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<LineTrace>(&robot, zone)
      ._()._().C<RestartAfterInterruption>()
      ._()._()._().Retry(2, 0ms)
      ._()._()._()._().Action<Grasp>(&robot)
      ._()._().Action<Run>([&] { ball = false; })
      .End();
  return tree;
}

// 射撃位置へ行き、光っている的に撃つ
bt::Tree score(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Score");
  tree.C<RestartAfterInterruption>()
      ._().StatefulSequence()
      ._()._().Action<LineTrace>(&robot, "shooting_spot")
      ._()._().Action<DetectTarget>(&robot, &bb.target)
      ._()._().Action<Aim>(&robot, &bb.target)
      ._()._().Action<Shoot>(&robot)
      .End();
  return tree;
}

// 手動時間. 玉のあるゾーンへ行って拾い、撃つ. 玉がなければ中央で待つ. 電池が減ったら充電する
bt::Tree teleop(Robot& robot, Blackboard& bb) {
  bt::Tree tree("Teleop");
  auto& zones = tree.C<RestartAfterInterruption>()
                    ._().StatefulSelector()
                    ._()._().Sequence()
                    ._()._()._().Condition([&](const bt::Context&) { return bb.battery >= 30; })
                    ._()._()._().C<RestartAfterInterruption>()
                    ._()._()._()._().StatefulSelector()
                    ._()._()._()._()._().C<RestartAfterInterruption>()
                    ._()._()._()._()._()._().StatefulSequence()
                    ._()._()._()._()._()._()._().C<RestartAfterInterruption>()
                    ._()._()._()._()._()._()._()._().StatefulSelector();
  for (int zone = 0; zone < 6; zone++) {
    bool& ball = bb.ball[zone];
    zones._()._()._()._()._()._()._()._()._().C<RestartAfterInterruption>()
        ._()._()._()._()._()._()._()._()._()._().StatefulSequence()
        ._()._()._()._()._()._()._()._()._()._()._().Condition([&ball](const bt::Context&) { return ball; })
        ._()._()._()._()._()._()._()._()._()._()._().Subtree(pick_up(robot, ball, "zone_" + std::to_string(zone + 1)));
  }
  zones._()._()._()._()._()._()._().Subtree(score(robot, bb))
      ._()._()._()._()._().Action<NavigateTo>(&robot, "center")
      ._()._().Subtree(recharge(robot, bb))
      .End();
  return tree;
}

bt::Tree match(Robot& robot, Blackboard& bb) {
  bt::Tree root("Match");
  root.Repeat(-1)
      ._().Selector()
      ._()._().Sequence()
      ._()._()._().Condition([&](const bt::Context&) { return !bb.emergency; })
      ._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._().StatefulSwitch()
      ._()._()._()._()._().Case([&](const bt::Context&) { return bb.phase == "setup"; })
      ._()._()._()._()._()._().Action<Run>([&] {
        bb.auto_done = false;
        bb.parked = false;
      })
      ._()._()._()._()._().Case([&](const bt::Context&) { return bb.phase == "auto"; })
      ._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._().StatefulSelector()
      ._()._()._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.auto_done; })
      ._()._()._()._()._()._()._()._().Subtree(autonomous(robot, bb))
      ._()._()._()._()._().Case([&](const bt::Context&) { return bb.phase == "teleop"; })
      ._()._()._()._()._()._().Subtree(teleop(robot, bb))
      ._()._()._()._()._().Case([&](const bt::Context&) { return bb.phase == "endgame"; })
      ._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._().StatefulSelector()
      ._()._()._()._()._()._()._()._().Condition([&](const bt::Context&) { return bb.parked; })
      ._()._()._()._()._()._()._()._().C<RestartAfterInterruption>()
      ._()._()._()._()._()._()._()._()._().StatefulSequence()
      ._()._()._()._()._()._()._()._()._()._().Action<LineTrace>(&robot, "park")
      ._()._()._()._()._()._()._()._()._()._().Action<Run>([&] { bb.parked = true; })
      ._()._().Condition([](const bt::Context&) { return true; })  // 失敗しても次の周回へ
      .End();
  return root;
}

}  // namespace

Latency run_scenario(scenario::Rule rule) {
  const char* name = scenario::rule_names[static_cast<int>(rule)];
  Robot robot(rule);
  Blackboard bb;

  bt::Tree root = [&] {
    switch (rule) {
      case scenario::Rule::Shooter: return shooter(robot, bb);
      case scenario::Rule::Relay: return relay(robot, bb);
      case scenario::Rule::Collector: return collector(robot, bb);
      case scenario::Rule::Sorter: return sorter(robot, bb);
      case scenario::Rule::Match: return match(robot, bb);
    }
    return shooter(robot, bb);
  }();
  bt::DynamicTreeBlob blob;
  root.BindTreeBlob(blob);
  bt::Context context;

  return scenario::run(
      name, "bt_cc", robot,
      [&] {
        ++context.seq;
        root.Tick(context);
      },
      // 購読コールバックからメンバー変数に書く
      [&](const std::vector<scenario::Reading>& readings) { bb.update(readings); });
}

}  // namespace bt_cc_engine

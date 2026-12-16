#include "scenarios/robot.hpp"

#include <algorithm>

namespace scenario {
namespace {

// 1試合 3分 = 18000 tick（1 tick = 10 ms）
constexpr uint64_t match_ticks = 18000;

// 色分けのフィーダーに届くブロックの色の順番（0〜3 は赤・緑・青・黄、4 は黒の不良品）. A・B のどちらで受け取っても次の色
constexpr std::array<int64_t, 11> block_colors = { 0, 1, 2, 3, 4, 1, 0, 3, 2, 0, 1 };
constexpr int64_t black = 4;
// 色の箱（赤・緑・青・黄）とボーナス箱. 入る数は色の箱が8個、ボーナス箱が4個
const std::array<const char*, 5> bins = { "red_bin", "green_bin", "blue_bin", "yellow_bin", "bonus_bin" };
constexpr std::array<int64_t, 5> bin_capacity = { 8, 8, 8, 8, 4 };
constexpr int64_t bonus_bin = 4;
// フィーダー A・B と、横のリセットボタン. ブロックが届く間隔と、詰まる間隔
const std::array<const char*, 2> feeders = { "feeder_a", "feeder_b" };
const std::array<const char*, 2> buttons = { "feeder_a_button", "feeder_b_button" };
constexpr std::array<uint64_t, 2> feed_period = { 50, 80 };
constexpr std::array<uint64_t, 2> jam_period = { 700, 900 };
// 審判が送る試合の局面
const std::array<const char*, 4> phase_names = { "setup", "auto", "teleop", "endgame" };
const std::array<std::string, 6> color_names = { "red", "green", "blue", "yellow", "black", "unknown" };
constexpr int64_t unknown = 5;

}  // namespace

Robot::Robot(Rule rule) : rule_(rule) {
  // 各地点まで移動にかかる tick 数
  switch (rule_) {
    case Rule::Shooter: break;
    case Rule::Relay:
      distances_ = { { "checkpoint1", 20 }, { "checkpoint2", 25 }, { "checkpoint3", 20 }, { "goal", 15 }, { "start", 30 } };
      break;
    case Rule::Collector:
      distances_ = { { "zone_a", 12 }, { "zone_b", 16 }, { "zone_c", 20 }, { "zone_d", 24 }, { "goal", 15 }, { "dock", 20 } };
      break;
    case Rule::Sorter:
      distances_ = { { "feeder_a", 12 },   { "feeder_b", 16 },    { "feeder_a_button", 14 }, { "feeder_b_button", 18 },
                     { "red_bin", 10 },    { "green_bin", 14 },   { "blue_bin", 18 },        { "yellow_bin", 22 },
                     { "bonus_bin", 16 },  { "reject_bin", 8 },   { "bin_storage", 20 },     { "dock", 20 },
                     { "start", 15 } };
      break;
    case Rule::Match:
      distances_ = { { "auto_spot_1", 20 }, { "auto_ball", 15 }, { "auto_spot_2", 15 }, { "zone_1", 10 }, { "zone_2", 14 },
                     { "zone_3", 18 },      { "zone_4", 12 },    { "zone_5", 16 },      { "zone_6", 20 }, { "shooting_spot", 15 },
                     { "center", 8 },       { "dock", 20 },      { "park", 20 } };
      break;
  }
}

uint64_t Robot::navigate(const std::string& goal) {
  // 走り出したら充電は止まる
  charging_ = false;
  destination_ = goal;
  // もうそこにいれば、すぐ着く
  if (goal == position_) return navigation_.send_goal(1);
  // フィーダーと横のリセットボタンの間は近い
  if (rule_ == Rule::Sorter) {
    for (int feeder = 0; feeder < 2; feeder++) {
      if ((at(feeders[feeder]) && goal == buttons[feeder]) || (at(buttons[feeder]) && goal == feeders[feeder])) return navigation_.send_goal(3);
    }
  }
  auto found = distances_.find(goal);
  return navigation_.send_goal(found == distances_.end() ? 10 : found->second);
}

uint64_t Robot::aim(int64_t target) {
  aiming_ = target;
  pose_.clear();
  return arm_.send_goal(6);
}

uint64_t Robot::move_arm(const std::string& pose) {
  pose_ = pose;
  return arm_.send_goal(5);
}

int Robot::feeder_here() const {
  for (int feeder = 0; feeder < 2; feeder++) {
    if (at(feeders[feeder])) return feeder;
  }
  return -1;
}

void Robot::finish_pose() {
  if (pose_ == "press") {
    // リセットボタンを押すと詰まりが解ける
    for (int feeder = 0; feeder < 2; feeder++) {
      if (at(buttons[feeder])) jammed_[feeder] = false;
    }
  } else if (pose_ == "take_bin") {
    // 置き場の空き箱を持ち上げる. 箱の位置で持ち上げるのは満杯の箱で、置き場に戻すだけ
    if (at("bin_storage") && spares_ > 0 && !carrying_spare_) {
      spares_--;
      carrying_spare_ = true;
    }
  } else if (pose_ == "put_bin" && carrying_spare_) {
    // 箱の位置に空き箱を置くと、その箱は空になる
    for (int bin = 0; bin < 5; bin++) {
      if (!at(bins[bin])) continue;
      filled_[bin] = 0;
      carrying_spare_ = false;
    }
  }
}

bool Robot::grasp() {
  if (++grasp_attempts_ % 2 == 1) return false;
  // 詰まっているフィーダーからは取れない
  if (rule_ == Rule::Sorter) {
    const int feeder = feeder_here();
    if (feeder >= 0 && jammed_[feeder]) return false;
  }
  auto found = items_.find(position_);
  if (found == items_.end() || !found->second) return false;
  found->second = false;
  carried_++;
  if (rule_ == Rule::Sorter) {
    held_color_ = block_colors[next_color_++ % block_colors.size()];
    // 13個に1個は、運ぶ途中（つかんでから 15 tick 後）で落ちる
    if (++grasped_ % 13 == 0) drop_at_ = tick_ + 15;
  }
  return true;
}

void Robot::release() {
  if (carried_ == 0) return;
  carried_--;
  if (rule_ != Rule::Sorter) {
    // 運ぶ競技は、正しい場所に置いたら得点
    if (at("goal")) score_++;
    return;
  }
  drop_at_ = 0;
  // 色の箱には同じ色で1点、ボーナス箱にはボーナス色で2点、不良品の箱には黒で1点. 満杯の箱からはあふれて0点
  for (int bin = 0; bin < 5; bin++) {
    if (!at(bins[bin])) continue;
    if (filled_[bin] >= bin_capacity[bin]) return;
    filled_[bin]++;
    if (bin == bonus_bin) {
      if (held_color_ == bonus_) score_ += 2;
    } else if (bin == held_color_) {
      score_++;
    }
    return;
  }
  if (at("reject_bin") && held_color_ == black) score_++;
}

void Robot::shoot() {
  if (carried_ == 0) return;
  carried_--;
  if (turret_ == lit_) score_++;
}

void Robot::step() {
  tick_++;
  const uint64_t t = tick_;

  // 審判と競技場
  switch (rule_) {
    case Rule::Shooter:
      emergency_ = t % 3000 >= 1500 && t % 3000 < 1550;
      lit_ = static_cast<int64_t>(t / 500 % 3);
      // 装填装置が 40 tick ごとに玉を1つ込める
      if (carried_ == 0 && t % 40 == 0) carried_ = 1;
      break;
    case Rule::Relay:
      blocked_ = t % 230 < 20;
      if (!items_["start"] && t % 100 == 0) items_["start"] = true;
      break;
    case Rule::Collector:
      for (int64_t zone = 0; zone < 4; zone++) {
        std::string name = std::string("zone_") + char('a' + zone);
        if (!items_[name] && t % (400 + 50 * zone) == 0) items_[name] = true;
      }
      break;
    case Rule::Sorter:
      emergency_ = t % 5000 >= 2500 && t % 5000 < 2550;
      timeout_ = t % 7000 >= 6000 && t % 7000 < 6100;
      for (int feeder = 0; feeder < 2; feeder++) {
        if (t % jam_period[feeder] == 0) jammed_[feeder] = true;
        // 詰まっている間はブロックが届かない
        bool& block = items_[feeders[feeder]];
        if (!jammed_[feeder] && !block && t % feed_period[feeder] == 0) block = true;
      }
      // ボーナス色は1000 tick 毎に変わり、そのとき審判がボーナス箱を空にする
      if (t % 1000 == 0) {
        bonus_ = static_cast<int64_t>(t / 1000 % 4);
        filled_[bonus_bin] = 0;
      }
      // 予備の箱は1500 tick 毎に3つまで補充される
      if (t % 1500 == 0) spares_ = 3;
      if (drop_at_ != 0 && t == drop_at_) {
        carried_ = 0;
        drop_at_ = 0;
      }
      break;
    case Rule::Match: {
      const uint64_t in_match = t % match_ticks;
      if (in_match == 0) {
        // 試合の始め. 玉を1つ積んでおき、自動フェーズで拾う玉を置く
        carried_ = 1;
        items_["auto_ball"] = true;
      }
      phase_ = in_match < 200 ? 0 : in_match < 1700 ? 1 : in_match < 16500 ? 2 : 3;
      emergency_ = t % 9000 >= 4500 && t % 9000 < 4600;
      blocked_ = t % 310 < 40;
      lit_ = static_cast<int64_t>(t / 500 % 3);
      for (int64_t zone = 0; zone < 6; zone++) {
        std::string name = "zone_" + std::to_string(zone + 1);
        if (!items_[name] && t % 400 == static_cast<uint64_t>(60 * zone)) items_[name] = true;
      }
      break;
    }
  }

  // 電池は 10 tick に1減り、充電場所で充電している間は3増える
  if (t % 10 == 0) battery_ = std::clamp<int64_t>(battery_ + (charging_ && at("dock") ? 3 : -1), 0, 100);

  // アクションサーバー
  if (navigation_.step(blocked_)) position_ = destination_;
  if (arm_.step(false)) {
    turret_ = aiming_;
    if (rule_ == Rule::Sorter) finish_pose();
  }
}

const std::vector<Reading>& Robot::readings() {
  readings_.clear();
  switch (rule_) {
    case Rule::Shooter:
      readings_ = { { "emergency", true, emergency_ }, { "loaded", true, carried_ > 0 }, { "lit", false, lit_ } };
      break;
    case Rule::Relay: {
      const bool time_up = tick_ % match_ticks >= 17000;
      const bool green = tick_ / 60 % 2 == 0;
      readings_ = { { "time_up", true, time_up }, { "baton", true, items_["start"] }, { "green", true, green } };
      break;
    }
    case Rule::Collector:
      readings_ = { { "battery", false, battery_ },     { "ball_a", true, items_["zone_a"] }, { "ball_b", true, items_["zone_b"] },
                    { "ball_c", true, items_["zone_c"] }, { "ball_d", true, items_["zone_d"] } };
      break;
    case Rule::Sorter:
      readings_ = { { "emergency", true, emergency_ },
                    { "timeout", true, timeout_ },
                    { "block_a", true, items_["feeder_a"] },
                    { "block_b", true, items_["feeder_b"] },
                    { "jam_a", true, jammed_[0] },
                    { "jam_b", true, jammed_[1] },
                    { "holding", true, carried_ > 0 },
                    { "bonus", false, 0, color_names[bonus_].c_str() },
                    { "spare", true, spares_ > 0 },
                    { "battery", false, battery_ } };
      break;
    case Rule::Match:
      readings_ = { { "emergency", true, emergency_ },    { "phase", false, 0, phase_names[phase_] },           { "battery", false, battery_ },
                    { "ball_1", true, items_["zone_1"] }, { "ball_2", true, items_["zone_2"] }, { "ball_3", true, items_["zone_3"] },
                    { "ball_4", true, items_["zone_4"] }, { "ball_5", true, items_["zone_5"] }, { "ball_6", true, items_["zone_6"] } };
      break;
  }
  return readings_;
}

const std::string& Robot::detect_color() {
  // 7回に1回は認識できない
  if (rule_ == Rule::Sorter && ++detections_ % 7 == 0) return color_names[unknown];
  return color_names[held_color_];
}

}  // namespace scenario

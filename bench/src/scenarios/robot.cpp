#include "scenarios/robot.hpp"

#include <algorithm>

namespace scenario {
namespace {

// 1試合 3分 = 18000 tick（1 tick = 10 ms）
constexpr uint64_t match_ticks = 18000;

// 色分けのフィーダーに届くブロックの色の順番
constexpr std::array<int64_t, 8> block_colors = { 0, 1, 2, 3, 1, 0, 2, 3 };
const std::array<const char*, 4> bins = { "red_bin", "green_bin", "blue_bin", "yellow_bin" };
// 審判が送る試合の局面
const std::array<const char*, 4> phase_names = { "setup", "auto", "teleop", "endgame" };
const std::array<std::string, 4> color_names = { "red", "green", "blue", "yellow" };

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
      distances_ = { { "red_bin", 10 },  { "green_bin", 14 },   { "blue_bin", 18 },
                     { "yellow_bin", 22 }, { "bin_storage", 20 }, { "feeder", 12 } };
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
  auto found = distances_.find(goal);
  return navigation_.send_goal(found == distances_.end() ? 10 : found->second);
}

uint64_t Robot::aim(int64_t target) {
  aiming_ = target;
  return arm_.send_goal(6);
}

uint64_t Robot::move_arm(const std::string&) { return arm_.send_goal(5); }

bool Robot::grasp() {
  if (++grasp_attempts_ % 2 == 1) return false;
  auto found = items_.find(position_);
  if (found == items_.end() || !found->second) return false;
  found->second = false;
  carried_++;
  if (rule_ == Rule::Sorter) held_color_ = block_colors[next_color_++ % block_colors.size()];
  return true;
}

void Robot::release() {
  if (carried_ == 0) return;
  carried_--;
  // 運ぶ競技は、正しい場所に置いたら得点
  if (rule_ == Rule::Sorter ? at(bins[held_color_]) : at("goal")) score_++;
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
      if (!items_["feeder"] && t % 50 == 0) items_["feeder"] = true;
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
  if (arm_.step(false)) turret_ = aiming_;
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
      readings_ = { { "emergency", true, emergency_ }, { "block", true, items_["feeder"] } };
      break;
    case Rule::Match:
      readings_ = { { "emergency", true, emergency_ },    { "phase", false, 0, phase_names[phase_] },           { "battery", false, battery_ },
                    { "ball_1", true, items_["zone_1"] }, { "ball_2", true, items_["zone_2"] }, { "ball_3", true, items_["zone_3"] },
                    { "ball_4", true, items_["zone_4"] }, { "ball_5", true, items_["zone_5"] }, { "ball_6", true, items_["zone_6"] } };
      break;
  }
  return readings_;
}

const std::string& Robot::detect_color() const { return color_names[held_color_]; }

}  // namespace scenario

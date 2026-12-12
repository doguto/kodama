#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "scenarios/robot.hpp"

namespace scenario {

// ブラックボードを持たないライブラリ（bt.cc・beehive）で、ノードが読み書きする値. ROS 2 のノードのメンバー変数に当たる.
// トピックの値は購読コールバック（update）が書き、ツリーの状態は葉が書く
struct Blackboard {
  // トピック
  bool emergency = false;
  bool loaded = false;
  int64_t lit = 0;
  bool time_up = false;
  bool baton = false;
  bool green = false;
  bool block = false;
  int64_t battery = 100;
  std::string phase;
  std::array<bool, 6> ball{};  // 玉拾いは ball_a〜ball_d、総合チーム戦は ball_1〜ball_6

  // ツリーの状態
  int64_t target = 0;
  std::string color;
  std::array<int64_t, 4> count{};  // 色分けの箱に入れた数（赤・緑・青・黄）
  bool auto_done = false;
  bool parked = false;

  void update(const std::vector<Reading>& readings) {
    for (const Reading& reading : readings) {
      const char* key = reading.key;
      if (std::strcmp(key, "emergency") == 0) emergency = reading.value != 0;
      else if (std::strcmp(key, "loaded") == 0) loaded = reading.value != 0;
      else if (std::strcmp(key, "lit") == 0) lit = reading.value;
      else if (std::strcmp(key, "time_up") == 0) time_up = reading.value != 0;
      else if (std::strcmp(key, "baton") == 0) baton = reading.value != 0;
      else if (std::strcmp(key, "green") == 0) green = reading.value != 0;
      else if (std::strcmp(key, "block") == 0) block = reading.value != 0;
      else if (std::strcmp(key, "battery") == 0) battery = reading.value;
      else if (std::strcmp(key, "phase") == 0) phase = reading.text;
      else if (std::strncmp(key, "ball_", 5) == 0) {
        const char suffix = key[5];
        ball[suffix >= 'a' ? suffix - 'a' : suffix - '1'] = reading.value != 0;
      }
    }
  }
};

}  // namespace scenario

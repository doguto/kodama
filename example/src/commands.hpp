#pragma once
#include <atomic>
#include <cstdint>

// 木から外へ出す指令。ROS の publish の代わりで、葉（tick スレッド）が書き、シミュレータのスレッドが読む。
// 外から木へ入る値は Tree::post で Blackboard に入れる
struct Commands {
  std::atomic<bool> charging{false};

  // 掴んだ回数。増えたらシミュレータがコンベアの物を取り除く
  std::atomic<uint32_t> grasps{0};
};

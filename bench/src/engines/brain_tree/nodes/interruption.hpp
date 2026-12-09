#pragma once
#include <cstdint>

namespace brain_tree_engine {

// BrainTree には halt がない. 中断されて前の tick に tick されなかったノードは Running のまま残るので、
// 次に入ったときに最初からやり直すかを、ラッパーが数える tick 数で判断する
struct Interruption {
  explicit Interruption(const uint64_t* tick) : tick(tick) {}
  const uint64_t* tick;
  uint64_t last_tick = 0;

  // 前の tick に続けて tick されていなければ true
  bool resumed_after_gap() {
    const bool gap = last_tick + 1 != *tick;
    last_tick = *tick;
    return gap;
  }
};

}  // namespace brain_tree_engine

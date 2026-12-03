#pragma once
#include <atomic>

// 実機の代わりの環境。葉（tick スレッド）とセンサスレッドの両方から触る
struct World {
  std::atomic<bool> charging{false};
  std::atomic<bool> item_present{false};
};

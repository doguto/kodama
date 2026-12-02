#pragma once
#include <atomic>

// グローバルな new の呼び出し回数。alloc_counter.cpp で new / delete を差し替えて数える
extern std::atomic<long long> allocation_count;

// 葉の処理が最適化で消えないようにする
inline volatile long long global_sink = 0;

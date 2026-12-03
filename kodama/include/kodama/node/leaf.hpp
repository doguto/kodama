#pragma once
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"

namespace kodama {

class Leaf {
 public:
  virtual ~Leaf() = default;

  // Running でない状態から入ったとき、tick の前に1回呼ばれる。pure なリーフには呼ばれない
  virtual void start(Context&) {}

  virtual Status tick(Context& context) = 0;

  // Running 中に外から中断されたときだけ呼ばれる
  virtual void halt() {}

  // 結果が入力ポートだけで決まる（副作用も内部状態もない）なら true。入力のバージョンでメモ化される
  bool pure = false;

  // 入力スロット。Binder が集めたものを Tree が設定する
  std::vector<SlotBase*> dependencies;
};

}  // namespace kodama

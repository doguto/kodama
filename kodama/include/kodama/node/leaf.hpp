#pragma once
#include <vector>

#include "kodama/blackboard/slot.hpp"
#include "kodama/core/status.hpp"
#include "kodama/node/context.hpp"

namespace kodama {

class Leaf {
 public:
  virtual ~Leaf() = default;
  virtual Status tick(Context& context) = 0;
  virtual void halt() {}

  // pure: 結果が入力ポートだけで決まる（副作用も内部状態もない）。
  // pure なリーフは入力のバージョンでメモ化される。
  bool pure = false;
  std::vector<SlotBase*> dependencies;  // 入力スロット。Binder が設定する
};

}  // namespace kodama

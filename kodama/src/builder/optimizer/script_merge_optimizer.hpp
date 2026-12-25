#pragma once
#include <memory>

#include "builder/ir/node.hpp"

namespace kodama::builder {

// Sequence / SequenceWithMemory で隣り合う Script を1つにまとめる。
// Script はいつも Success を返して同じ tick のうちに次へ進むので、文を続けて実行しても結果は変わらない。
// Fallback では Script の Success で止まるので、まとめない
class ScriptMergeOptimizer {
 public:
  // 書き換えたら true
  bool optimize(std::unique_ptr<ir::Node>& node) const;
};

}  // namespace kodama::builder
